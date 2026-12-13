#define F_CPU 16000000UL

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include <stdbool.h>
#include <stdint.h>

#define STC_PWR_DDR   DDRD
#define STC_PWR_PORT  PORTD
#define STC_PWR_PIN   PD4    // D4 -> VCC STC8G1K

#define STC_UART_DDR  DDRB
#define STC_UART_PORT PORTB
#define STC_UART_PINR PINB
#define STC_RX_PIN    PB0    // D8 <- P3.1 (TxD) STC8G1K
#define STC_TX_PIN    PB1    // D9 -> P3.0 (RxD) STC8G1K

// Receive buffer from STC8G1K
#define STC_RX_BUF_SIZE 64
volatile uint8_t stc_rx_buf[STC_RX_BUF_SIZE];
volatile uint8_t stc_rx_head = 0;
volatile uint8_t stc_rx_tail = 0;

// Receive buffer from PC (stcgal) — increased for flash write packets (up to 128+ bytes)
#define PC_RX_BUF_SIZE 256
volatile uint8_t pc_rx_buf[PC_RX_BUF_SIZE];
volatile uint8_t pc_rx_head = 0;
volatile uint8_t pc_rx_tail = 0;

// --- Hardware UART0 (PC communication via USB) ---
void hw_uart_init(uint32_t baud) {
    uint16_t ubrr = (F_CPU / (8UL * baud)) - 1;
    UCSR0A = (1 << U2X0);
    UBRR0H = (uint8_t)(ubrr >> 8);
    UBRR0L = (uint8_t)ubrr;
    // Enable receiver, transmitter, and RX complete interrupt from PC
    UCSR0B = (1 << RXEN0) | (1 << TXEN0) | (1 << RXCIE0);
    // stcgal opens the port in 8E1 mode (8 data bits, Even parity, 1 stop bit)
    UCSR0C = (1 << UPM01) | (1 << UCSZ01) | (1 << UCSZ00);
}

// Interrupt on receiving a byte from PC (stcgal)
ISR(USART_RX_vect) {
    uint8_t data = UDR0;
    uint8_t next_head = (pc_rx_head + 1) % PC_RX_BUF_SIZE;
    if (next_head != pc_rx_tail) {
        pc_rx_buf[pc_rx_head] = data;
        pc_rx_head = next_head;
    }
}

static inline void hw_uart_write(uint8_t data) {
    while (!(UCSR0A & (1 << UDRE0)));
    UDR0 = data;
}

// --- PCINT0 falling edge interrupt on pin PB0 (D8) — receiving from STC8G1K ---
ISR(PCINT0_vect) {
    // Trigger only on falling edge (start bit = 0)
    if (STC_UART_PINR & (1 << STC_RX_PIN)) {
        return;
    }

    // Wait until the middle of the start bit (416.67 / 2 = 208 us)
    _delay_us(208);
    if (STC_UART_PINR & (1 << STC_RX_PIN)) {
        return; // Помеха
    }

    // Disable only PCINT0 while receiving this byte,
    // but allow USART_RX_vect interrupt from PC!
    PCICR &= ~(1 << PCIE0);
    sei();

    uint8_t data = 0;
    for (uint8_t i = 0; i < 8; i++) {
        _delay_us(415); // Accounting for loop overhead
        if (STC_UART_PINR & (1 << STC_RX_PIN)) {
            data |= (1 << i);
        }
    }

    // Skip parity bit (416 us) and wait until the middle of the stop bit (208 us)
    _delay_us(416 + 208);

    uint8_t next_head = (stc_rx_head + 1) % STC_RX_BUF_SIZE;
    if (next_head != stc_rx_tail) {
        stc_rx_buf[stc_rx_head] = data;
        stc_rx_head = next_head;
    }

    cli();
    PCIFR |= (1 << PCIF0);
    PCICR |= (1 << PCIE0);
}

// --- Software UART transmission 2400 8E1 to STC8G1K (PB1 / D9) ---
void sw_uart_tx_8e1(uint8_t data) {
    uint8_t parity = 0;

    // Do NOT disable PCIE0 here! STC8G responds almost instantly
    // after the stop bit of the last byte in the packet.

    // Start bit
    STC_UART_PORT &= ~(1 << STC_TX_PIN);
    _delay_us(416);

    // 8 data bits + parity calculation
    for (uint8_t i = 0; i < 8; i++) {
        if (data & (1 << i)) {
            STC_UART_PORT |= (1 << STC_TX_PIN);
            parity ^= 1;
        } else {
            STC_UART_PORT &= ~(1 << STC_TX_PIN);
        }
        _delay_us(415);
    }

    // Parity bit (Even)
    if (parity) {
        STC_UART_PORT |= (1 << STC_TX_PIN);
    } else {
        STC_UART_PORT &= ~(1 << STC_TX_PIN);
    }
    _delay_us(416);

    // Stop bit
    STC_UART_PORT |= (1 << STC_TX_PIN);
    _delay_us(416);
}

// --- Cold power reset for STC8G1K ---
void stc_cold_reset(void) {
    PCICR &= ~(1 << PCIE0);

    // Cut power to STC and set TX to Hi-Z (input without pull-up)
    STC_PWR_PORT &= ~(1 << STC_PWR_PIN);
    STC_UART_DDR &= ~(1 << STC_TX_PIN);
    STC_UART_PORT &= ~(1 << STC_TX_PIN);
    STC_UART_PORT &= ~(1 << STC_RX_PIN); // Disable pull-up on RX to avoid phantom powering STC

    _delay_ms(400); // Full discharge of STC power supply capacitors

    // Enable pull-up on RX, set TX to HIGH, and power on STC
    STC_UART_PORT |= (1 << STC_RX_PIN);
    STC_UART_PORT |= (1 << STC_TX_PIN);
    STC_UART_DDR |= (1 << STC_TX_PIN);
    STC_PWR_PORT |= (1 << STC_PWR_PIN);

    // Reset STC receive buffer
    stc_rx_head = 0;
    stc_rx_tail = 0;

    PCIFR |= (1 << PCIF0);
    PCICR |= (1 << PCIE0);
}

int main(void) {
    // Configure STC power control pin
    STC_PWR_DDR |= (1 << STC_PWR_PIN);
    STC_PWR_PORT &= ~(1 << STC_PWR_PIN); // STC is powered off initially

    // Configure STC power control pin
    STC_UART_DDR &= ~(1 << STC_RX_PIN);
    STC_UART_PORT &= ~(1 << STC_RX_PIN);

    // Configure PCINT0 interrupt on pin PB0 (D8)
    PCMSK0 |= (1 << PCINT0);

    hw_uart_init(2400);
    sei();

    bool stc_powered = false;

    while (1) {
        // 1. Process data from PC receive buffer (stcgal -> STC8G)
        if (pc_rx_head != pc_rx_tail) {
            uint8_t pc_byte = pc_rx_buf[pc_rx_tail];
            pc_rx_tail = (pc_rx_tail + 1) % PC_RX_BUF_SIZE;

            if (!stc_powered) {
                stc_cold_reset();
                stc_powered = true;
            }
            sw_uart_tx_8e1(pc_byte);
        }

        // 2. Process data from STC8G receive buffer (STC8G -> stcgal)
        if (stc_rx_head != stc_rx_tail) {
            uint8_t stc_byte = stc_rx_buf[stc_rx_tail];
            stc_rx_tail = (stc_rx_tail + 1) % STC_RX_BUF_SIZE;
            hw_uart_write(stc_byte);
        }
    }
}

