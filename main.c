#include <stdint.h>
#include <stdbool.h>

/* Регистры портов STC8G1K08 */
__sfr __at (0x90) P1;
__sfr __at (0x91) P1M1;
__sfr __at (0x92) P1M0;

__sfr __at (0xB0) P3;
__sfr __at (0xB1) P3M1;
__sfr __at (0xB2) P3M0;

__sfr __at (0xC8) P5;
__sfr __at (0xC9) P5M1;
__sfr __at (0xCA) P5M0;

__sfr __at (0xBA) P_SW2;

#define P1IE (*(unsigned char volatile __xdata *)0xFE31)
#define P3IE (*(unsigned char volatile __xdata *)0xFE33)
#define P5IE (*(unsigned char volatile __xdata *)0xFE35)

/* Карта пинов SOP-16 */
__sbit __at (0x90) BTN_MODE;   // P1.0 (нога 1) - Часы / Минуты / Сохранить
__sbit __at (0x91) BTN_PLUS;   // P1.1 (нога 2) - +1 (автоповтор через 880 мс)
__sbit __at (0x96) BTN_MINUS;  // P1.6 (нога 3) - -1 (автоповтор через 880 мс)
__sbit __at (0x97) BTN_ZERO;   // P1.7 (нога 4) - Коротко: разделитель | Долго (1 с): 00 сек
__sbit __at (0xCC) BUZZER;     // P5.4 (нога 5) - PNP S8550 (0 = звук)

__sbit __at (0xB2) HC_CLK;     // P3.2 (нога 11) - 74HC595 SH_CP
__sbit __at (0xB3) DS_RST;     // P3.3 (нога 12) - DS1302 RST
__sbit __at (0xB4) HC_DATA;    // P3.4 (нога 13) - 74HC595 DS
__sbit __at (0xB5) DS_IO;      // P3.5 (нога 14) - DS1302 I/O
__sbit __at (0xB6) DS_CLK;     // P3.6 (нога 15) - DS1302 SCLK
__sbit __at (0xB7) HC_LATCH;   // P3.7 (нога 16) - 74HC595 ST_CP

/* Адрес ячейки User RAM в DS1302 (питается от CR2032) */
#define DS1302_RAM_COLON_ADDR 0xC0
#define COLON_MAGIC_ON        0xA1
#define COLON_MAGIC_OFF       0xA0

const uint8_t DIGITS[10] = {
    0x77, 0x24, 0x5D, 0x6D, 0x2E, 0x6B, 0x7B, 0x25, 0x7F, 0x6F
};

void delay_us(uint8_t us) {
    while (us--) {
        __asm nop __endasm;
        __asm nop __endasm;
        __asm nop __endasm;
        __asm nop __endasm;
        __asm nop __endasm;
        __asm nop __endasm;
    }
}

void delay_ms(uint16_t ms) {
    uint16_t i;
    while (ms--) {
        for (i = 0; i < 850; i++) {
            __asm nop __endasm;
        }
    }
}

void beep(uint16_t ms) {
    BUZZER = 0;
    delay_ms(ms);
    BUZZER = 1;
}

/* --- 74HC595 --- */
void hc595_send_byte(uint8_t data) {
    uint8_t i;
    for (i = 0; i < 8; i++) {
        HC_DATA = (data & 0x80) ? 1 : 0;
        delay_us(3);
        HC_CLK = 1;
        delay_us(3);
        HC_CLK = 0;
        delay_us(3);
        data <<= 1;
    }
}

void display_update(uint8_t d0, uint8_t d1, uint8_t d2, uint8_t d3, bool colon) {
    uint8_t dot = colon ? 0x80 : 0x00;
    HC_LATCH = 0;
    delay_us(3);
    hc595_send_byte(d3 | dot);
    hc595_send_byte(d2 | dot);
    hc595_send_byte(d1 | dot);
    hc595_send_byte(d0 | dot);
    delay_us(3);
    HC_LATCH = 1;
    delay_us(6);
    HC_LATCH = 0;
}

/* --- DS1302 --- */
void ds1302_io_out(void) {
    P3M1 &= ~(1 << 5);
    P3M0 |= (1 << 5);
}

void ds1302_io_in(void) {
    P3M1 |= (1 << 5);
    P3M0 &= ~(1 << 5);
}

void ds1302_write_byte(uint8_t byte) {
    uint8_t i;
    ds1302_io_out();
    for (i = 0; i < 8; i++) {
        DS_IO = (byte & 0x01) ? 1 : 0;
        delay_us(8);
        DS_CLK = 1;
        delay_us(8);
        DS_CLK = 0;
        delay_us(4);
        byte >>= 1;
    }
}

uint8_t ds1302_read_byte(void) {
    uint8_t i, byte = 0;
    ds1302_io_in();
    delay_us(4);
    for (i = 0; i < 8; i++) {
        byte >>= 1;
        if (DS_IO) byte |= 0x80;
        DS_CLK = 1;
        delay_us(8);
        DS_CLK = 0;
        delay_us(8);
    }
    return byte;
}

void ds1302_write_reg(uint8_t addr, uint8_t val) {
    DS_RST = 0;
    DS_CLK = 0;
    delay_us(10);
    DS_RST = 1;
    delay_us(10);
    ds1302_write_byte(addr);
    ds1302_write_byte(val);
    DS_RST = 0;
    delay_us(10);
}

uint8_t ds1302_read_reg(uint8_t addr) {
    uint8_t val;
    DS_RST = 0;
    DS_CLK = 0;
    delay_us(10);
    DS_RST = 1;
    delay_us(10);
    ds1302_write_byte(addr | 0x01);
    val = ds1302_read_byte();
    DS_RST = 0;
    delay_us(10);
    return val;
}

/* Сохранение и чтение флага разделителя в User RAM DS1302 */
void ds1302_save_colon(bool enabled) {
    ds1302_write_reg(0x8E, 0x00); // WP = 0
    ds1302_write_reg(DS1302_RAM_COLON_ADDR, enabled ? COLON_MAGIC_ON : COLON_MAGIC_OFF);
    ds1302_write_reg(0x8E, 0x80); // WP = 1
}

bool ds1302_load_colon(void) {
    uint8_t val = ds1302_read_reg(DS1302_RAM_COLON_ADDR);
    if (val == COLON_MAGIC_OFF) return false;
    return true; // По умолчанию (или при COLON_MAGIC_ON) разделитель включён
}

uint8_t bcd_to_dec(uint8_t bcd) {
    return ((bcd >> 4) * 10) + (bcd & 0x0F);
}

uint8_t dec_to_bcd(uint8_t dec) {
    return ((dec / 10) << 4) | (dec % 10);
}

void ds1302_init(void) {
    uint8_t sec, hr;
    ds1302_write_reg(0x8E, 0x00);
    sec = ds1302_read_reg(0x80);
    if (sec & 0x80) {
        ds1302_write_reg(0x80, sec & 0x7F);
    }
    hr = ds1302_read_reg(0x84);
    if (hr & 0x80) {
        ds1302_write_reg(0x84, hr & 0x3F);
    }
    ds1302_write_reg(0x8E, 0x80);
}

void ds1302_get_time(uint8_t *h, uint8_t *m, uint8_t *s) {
    uint8_t raw_s, raw_m, raw_h;
    DS_RST = 0;
    DS_CLK = 0;
    delay_us(10);
    DS_RST = 1;
    delay_us(10);
    ds1302_write_byte(0xBF);
    raw_s = ds1302_read_byte() & 0x7F;
    raw_m = ds1302_read_byte() & 0x7F;
    raw_h = ds1302_read_byte() & 0x3F;
    DS_RST = 0;
    delay_us(10);

    *s = bcd_to_dec(raw_s);
    *m = bcd_to_dec(raw_m);
    *h = bcd_to_dec(raw_h);
}

void ds1302_set_time(uint8_t h, uint8_t m, uint8_t s) {
    ds1302_write_reg(0x8E, 0x00);
    DS_RST = 0;
    DS_CLK = 0;
    delay_us(10);
    DS_RST = 1;
    delay_us(10);
    ds1302_write_byte(0xBE);
    ds1302_write_byte(dec_to_bcd(s) & 0x7F);
    ds1302_write_byte(dec_to_bcd(m));
    ds1302_write_byte(dec_to_bcd(h) & 0x3F);
    ds1302_write_byte(0x01);
    ds1302_write_byte(0x01);
    ds1302_write_byte(0x01);
    ds1302_write_byte(0x26);
    ds1302_write_byte(0x80);
    DS_RST = 0;
    delay_us(10);
}

uint8_t read_buttons_raw(void) {
    uint8_t b = 0;
    if (BTN_MODE)  b |= 0x01;
    if (BTN_PLUS)  b |= 0x02;
    if (BTN_MINUS) b |= 0x04;
    if (BTN_ZERO)  b |= 0x08;
    return b;
}

void port_init(void) {
    P_SW2 |= 0x80;
    P1IE = (uint8_t)0xFF;
    P3IE = (uint8_t)0xFF;
    P5IE = (uint8_t)0xFF;
    P_SW2 &= ~0x80;

    P1M1 = 0x00;
    P1M0 = 0x00;
    P1 = 0xFF;

    P3M1 = 0x00;
    P3M0 = (1 << 2) | (1 << 3) | (1 << 4) | (1 << 6) | (1 << 7);

    P5M1 = 0x00;
    P5M0 = (1 << 4);

    BUZZER = 1;
    HC_CLK = 0;
    HC_LATCH = 0;
    DS_RST = 0;
    DS_CLK = 0;
}

void main(void) {
    uint8_t hour = 12, min = 0, sec = 0;
    uint8_t edit_mode = 0;       // 0: ход, 1: часы, 2: минуты
    bool colon_enabled = true;
    uint8_t poll_cnt = 0;
    uint8_t blink_cnt = 0;
    bool blink_state = true;

    uint8_t plus_hold = 0;
    uint8_t minus_hold = 0;
    uint8_t zero_hold = 0;
    bool zero_long_done = false;

    uint8_t d0, d1, d2, d3;
    uint8_t btn_idle;

    port_init();
    ds1302_init();
    colon_enabled = ds1302_load_colon(); // Загружаем сохранённое состояние разделителя

    ds1302_get_time(&hour, &min, &sec);
    if (hour > 23) hour = 12;
    if (min > 59) min = 0;
    if (sec > 59) sec = 0;

    delay_ms(40);
    btn_idle = read_buttons_raw();

    while (1) {
        if (edit_mode == 0) {
            if (++poll_cnt >= 5) {
                poll_cnt = 0;
                ds1302_get_time(&hour, &min, &sec);
                if (hour > 23) hour = 0;
                if (min > 59) min = 0;
                if (sec > 59) sec = 0;
            }
        }

        uint8_t btn_now = read_buttons_raw() ^ btn_idle;

        /* 1. Кнопка MODE: Часы -> Минуты -> Сохранить */
        if (btn_now & 0x01) {
            delay_ms(20);
            if ((read_buttons_raw() ^ btn_idle) & 0x01) {
                beep(2);
                edit_mode = (edit_mode + 1) % 3;
                if (edit_mode == 0) {
                    ds1302_set_time(hour, min, sec);
                    poll_cnt = 5;
                }
                blink_state = true;
                blink_cnt = 0;
                while ((read_buttons_raw() ^ btn_idle) & 0x01);
            }
        }

        /* 2. Кнопка PLUS (+): одиночный шаг сразу, автоповтор через 880 мс каждые 160 мс */
        if (edit_mode > 0 && (btn_now & 0x02)) {
            if (plus_hold == 0 || (plus_hold >= 44 && ((plus_hold - 44) % 8) == 0)) {
                beep(2);
                if (edit_mode == 1) hour = (hour + 1) % 24;
                else if (edit_mode == 2) min = (min + 1) % 60;
                blink_state = true;
                blink_cnt = 0;
            }
            if (plus_hold < 250) plus_hold++;
        } else {
            plus_hold = 0;
        }

        /* 3. Кнопка MINUS (-): одиночный шаг сразу, автоповтор через 880 мс каждые 160 мс */
        if (edit_mode > 0 && (btn_now & 0x04)) {
            if (minus_hold == 0 || (minus_hold >= 44 && ((minus_hold - 44) % 8) == 0)) {
                beep(2);
                if (edit_mode == 1) hour = (hour == 0) ? 23 : hour - 1;
                else if (edit_mode == 2) min = (min == 0) ? 59 : min - 1;
                blink_state = true;
                blink_cnt = 0;
            }
            if (minus_hold < 250) minus_hold++;
        } else {
            minus_hold = 0;
        }

        /* 4. Кнопка ZERO: коротко = вкл/выкл разделитель (с сохранением в DS1302), долго (1 с) = 00 сек */
        if (btn_now & 0x08) {
            if (zero_hold < 250) zero_hold++;
            if (zero_hold == 50 && !zero_long_done) {
                zero_long_done = true;
                beep(18);
                sec = 0;
                ds1302_set_time(hour, min, 0);
                edit_mode = 0;
                poll_cnt = 5;
            }
        } else {
            if (zero_hold >= 2 && !zero_long_done) {
                beep(2);
                colon_enabled = !colon_enabled;
                ds1302_save_colon(colon_enabled); // Сохраняем в RAM DS1302
            }
            zero_hold = 0;
            zero_long_done = false;
        }

d0 = DIGITS[hour / 10];
d1 = DIGITS[hour % 10];
d2 = DIGITS[min / 10];
d3 = DIGITS[min % 10];
if (edit_mode > 0 && !blink_state) {
if (edit_mode == 1) { d0 = 0x00; d1 = 0x00; }
else if (edit_mode == 2) { d2 = 0x00; d3 = 0x00; }
}
bool colon = (edit_mode == 0) ? (colon_enabled && ((sec % 2) == 0)) : true;
display_update(d0, d1, d2, d3, colon);
delay_ms(20);
if (++blink_cnt >= 15) {
blink_cnt = 0;
blink_state = !blink_state;
}
}
}
