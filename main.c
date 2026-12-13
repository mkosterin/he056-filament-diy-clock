#include <stdint.h>
#include <stdbool.h>

/* STC8G1K08 Port Registers */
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

/* SOP-16 Pinout Mapping */
__sbit __at (0x90) BTN_MODE;   // P1.0 (Pin 1)  - Menu / Mode button
__sbit __at (0x91) BTN_PLUS;   // P1.1 (Pin 2)  - Increment (+1, auto-repeat after 880 ms)
__sbit __at (0x96) BTN_MINUS;  // P1.6 (Pin 3)  - Decrement (-1, auto-repeat after 880 ms)
__sbit __at (0x97) BTN_ZERO;   // P1.7 (Pin 4)  - Menu: Save & Exit | Clock: Short=Colon, Long(1s)=00s
__sbit __at (0xCC) BUZZER;     // P5.4 (Pin 5)  - PNP S8550 buzzer driver (active low)

__sbit __at (0xB2) HC_CLK;     // P3.2 (Pin 11) - 74HC595 SH_CP (Shift Clock)
__sbit __at (0xB3) DS_RST;     // P3.3 (Pin 12) - DS1302 RST / CE
__sbit __at (0xB4) HC_DATA;    // P3.4 (Pin 13) - 74HC595 DS (Serial Data)
__sbit __at (0xB5) DS_IO;      // P3.5 (Pin 14) - DS1302 I/O (Data)
__sbit __at (0xB6) DS_CLK;     // P3.6 (Pin 15) - DS1302 SCLK (Serial Clock)
__sbit __at (0xB7) HC_LATCH;   // P3.7 (Pin 16) - 74HC595 ST_CP (Storage Latch)

/* DS1302 Battery-Backed User RAM Addresses (CR2032, even addresses 0xC0..0xCA) */
#define RAM_COLON_ADDR        0xC0
#define RAM_NIGHT_START_ADDR  0xC2
#define RAM_NIGHT_END_ADDR    0xC4
#define RAM_NIGHT_BRIGHT_ADDR 0xC6
#define RAM_TRIM_ADDR         0xC8
#define RAM_MAGIC_ADDR        0xCA
#define RAM_MAGIC_VAL         0x5C

/* 7-Segment Font Map (0-9) for 74HC595 */
const uint8_t DIGITS[10] = {
    0x77, 0x24, 0x5D, 0x6D, 0x2E, 0x6B, 0x7B, 0x25, 0x7F, 0x6F
};

/* Special Characters for Setup Menus ("br", "Co", and "-") */
#define CHAR_B     0x7A  // 'b': F, G, E, C, D
#define CHAR_R     0x18  // 'r': E, G
#define CHAR_C     0x53  // 'C': A, F, E, D
#define CHAR_O     0x78  // 'o': G, E, C, D
#define CHAR_MINUS 0x08  // '-': Middle segment G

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

/* Ultra-short quiet tactile click (~150 us) */
void click(void) {
    BUZZER = 0;
    delay_us(150);
    BUZZER = 1;
}

void beep(uint16_t ms) {
    BUZZER = 0;
    delay_ms(ms);
    BUZZER = 1;
}

/* --- Fast 74HC595 Shift Routines for Software PWM --- */
void hc595_send_byte_fast(uint8_t data) {
    uint8_t i;
    for (i = 0; i < 8; i++) {
        HC_DATA = (data & 0x80) ? 1 : 0;
        __asm nop __endasm;
        HC_CLK = 1;
        __asm nop __endasm;
        HC_CLK = 0;
        data <<= 1;
    }
}

void display_raw_fast(uint8_t b0, uint8_t b1, uint8_t b2, uint8_t b3) {
    HC_LATCH = 0;
    hc595_send_byte_fast(b3);
    hc595_send_byte_fast(b2);
    hc595_send_byte_fast(b1);
    hc595_send_byte_fast(b0);
    HC_LATCH = 1;
    __asm nop __endasm;
    HC_LATCH = 0;
}

/* Renders a single ~15 ms PWM frame with brightness from 1 (2%) to 50 (100%) */
void display_pwm_frame(uint8_t d0, uint8_t d1, uint8_t d2, uint8_t d3, bool colon, uint8_t brightness) {
    uint8_t dot = colon ? 0x80 : 0x00;
    uint8_t b0 = d0 | dot;
    uint8_t b1 = d1 | dot;
    uint8_t b2 = d2 | dot;
    uint8_t b3 = d3 | dot;

    if (brightness >= 50) {
        display_raw_fast(b0, b1, b2, b3);
        delay_ms(15);
    } else {
        uint8_t step;
        if (brightness < 1) brightness = 1;
        for (step = 0; step < 50; step++) {
            if (step < brightness) {
                display_raw_fast(b0, b1, b2, b3);
            } else {
                display_raw_fast(0x00, 0x00, 0x00, 0x00);
            }
            delay_us(240);
        }
    }
}

/* --- DS1302 RTC Driver --- */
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

void ds1302_save_settings(bool colon_en, uint8_t n_start, uint8_t n_end, uint8_t n_bright, int8_t trim_sec) {
    ds1302_write_reg(0x8E, 0x00);
    ds1302_write_reg(RAM_COLON_ADDR, colon_en ? 1 : 0);
    ds1302_write_reg(RAM_NIGHT_START_ADDR, n_start);
    ds1302_write_reg(RAM_NIGHT_END_ADDR, n_end);
    ds1302_write_reg(RAM_NIGHT_BRIGHT_ADDR, n_bright);
    ds1302_write_reg(RAM_TRIM_ADDR, (uint8_t)trim_sec);
    ds1302_write_reg(RAM_MAGIC_ADDR, RAM_MAGIC_VAL);
    ds1302_write_reg(0x8E, 0x80);
}

void ds1302_load_settings(bool *colon_en, uint8_t *n_start, uint8_t *n_end, uint8_t *n_bright, int8_t *trim_sec) {
    if (ds1302_read_reg(RAM_MAGIC_ADDR) == RAM_MAGIC_VAL) {
        uint8_t c = ds1302_read_reg(RAM_COLON_ADDR);
        uint8_t s = ds1302_read_reg(RAM_NIGHT_START_ADDR);
        uint8_t e = ds1302_read_reg(RAM_NIGHT_END_ADDR);
        uint8_t b = ds1302_read_reg(RAM_NIGHT_BRIGHT_ADDR);
        int8_t  t = (int8_t)ds1302_read_reg(RAM_TRIM_ADDR);

        *colon_en = (c != 0);
        *n_start = (s < 24) ? s : 23;
        *n_end = (e < 24) ? e : 6;
        *n_bright = (b >= 1 && b <= 50) ? b : 5;
        *trim_sec = (t >= -9 && t <= 9) ? t : 0;
    } else {
        *colon_en = true;
        *n_start = 23;
        *n_end = 6;
        *n_bright = 5;
        *trim_sec = 0;
        ds1302_save_settings(*colon_en, *n_start, *n_end, *n_bright, *trim_sec);
    }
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
    ds1302_write_reg(0x8E, 0x00); // WP = 0
    DS_RST = 0;
    DS_CLK = 0;
    delay_us(15);
    DS_RST = 1;
    delay_us(15);
    ds1302_write_byte(0xBE); // Clock Burst Write (8 bytes total)
    ds1302_write_byte(dec_to_bcd(s) & 0x7F);
    ds1302_write_byte(dec_to_bcd(m));
    ds1302_write_byte(dec_to_bcd(h) & 0x3F);
    ds1302_write_byte(0x01);
    ds1302_write_byte(0x01);
    ds1302_write_byte(0x01);
    ds1302_write_byte(0x26);
    ds1302_write_byte(0x00); // Control register (WP = 0)
    DS_RST = 0;
    delay_us(20);
    ds1302_write_reg(0x8E, 0x80); // WP = 1
}

bool is_night_time(uint8_t cur_hour, uint8_t start_h, uint8_t end_h) {
    if (start_h == end_h) return false;
    if (start_h < end_h) return (cur_hour >= start_h && cur_hour < end_h);
    return (cur_hour >= start_h || cur_hour < end_h);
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
    uint8_t edit_mode = 0; // 0: clock, 1: hours, 2: mins, 3: night start, 4: night end, 5: brightness, 6: trim
    bool time_edited = false;

    bool colon_enabled = true;
    uint8_t night_start = 23;
    uint8_t night_end = 6;
    uint8_t night_bright = 5;
    int8_t  trim_sec = 0;
    bool trim_done_today = false;

    uint8_t poll_cnt = 0;
    uint8_t blink_cnt = 0;
    bool blink_state = true;

    uint8_t plus_hold = 0;
    uint8_t minus_hold = 0;
    uint8_t zero_hold = 0;
    bool zero_long_done = false;

    uint8_t d0 = 0, d1 = 0, d2 = 0, d3 = 0;
    uint8_t btn_idle;

    port_init();
    ds1302_init();
    ds1302_load_settings(&colon_enabled, &night_start, &night_end, &night_bright, &trim_sec);

    ds1302_get_time(&hour, &min, &sec);
    if (hour > 23) hour = 12;
    if (min > 59) min = 0;
    if (sec > 59) sec = 0;

    delay_ms(40);
    btn_idle = read_buttons_raw();

    while (1) {
        /* Keep polling RTC unless user is actively editing hours or minutes */
        if (edit_mode != 1 && edit_mode != 2) {
            if (++poll_cnt >= 6) {
                poll_cnt = 0;
                ds1302_get_time(&hour, &min, &sec);
                if (hour > 23) hour = 0;
                if (min > 59) min = 0;
                if (sec > 59) sec = 0;

                /* Daily digital drift compensation at 03:00 */
                if (edit_mode == 0 && hour == 3 && min == 0) {
                    if (!trim_done_today && trim_sec != 0) {
                        if (trim_sec > 0 && sec == 0) {
                            sec = (uint8_t)trim_sec;
                            ds1302_set_time(hour, min, sec);
                            trim_done_today = true;
                        } else if (trim_sec < 0 && sec == 59) {
                            sec = (uint8_t)(59 + trim_sec);
                            ds1302_set_time(hour, min, sec);
                            trim_done_today = true;
                        }
                    }
                } else if (hour != 3 || min != 0) {
                    trim_done_today = false;
                }
            }
        }

        uint8_t btn_now = read_buttons_raw() ^ btn_idle;

        /* 1. MODE Button: Hours(1) -> Mins(2) -> Night On(3) -> Night Off(4) -> Bright(5) -> Trim(6) -> Clock(0) */
        if (btn_now & 0x01) {
            delay_ms(20);
            if ((read_buttons_raw() ^ btn_idle) & 0x01) {
                click();
                uint8_t next_mode = (edit_mode + 1) % 7;

                /* Save edited time right when leaving hours/minutes setup (step 2 -> 3) */
                if (edit_mode == 2 && next_mode == 3 && time_edited) {
                    ds1302_set_time(hour, min, sec);
                    time_edited = false;
                    poll_cnt = 6;
                }

                edit_mode = next_mode;

                if (edit_mode == 0) {
                    if (time_edited) {
                        ds1302_set_time(hour, min, sec);
                        time_edited = false;
                        delay_ms(5);
                    }
                    ds1302_save_settings(colon_enabled, night_start, night_end, night_bright, trim_sec);
                    poll_cnt = 6;
                }
                blink_state = true;
                blink_cnt = 0;
                while ((read_buttons_raw() ^ btn_idle) & 0x01);
            }
        }

        /* 2. PLUS Button (+): single step immediately, auto-repeat after ~880 ms */
        if (edit_mode > 0 && (btn_now & 0x02)) {
            if (plus_hold == 0 || (plus_hold >= 55 && ((plus_hold - 55) % 10) == 0)) {
                click();
                if (edit_mode == 1) { hour = (hour + 1) % 24; time_edited = true; }
                else if (edit_mode == 2) { min = (min + 1) % 60; time_edited = true; }
                else if (edit_mode == 3) night_start = (night_start + 1) % 24;
                else if (edit_mode == 4) night_end = (night_end + 1) % 24;
                else if (edit_mode == 5) night_bright = (night_bright < 50) ? (night_bright + 1) : 1;
                else if (edit_mode == 6) trim_sec = (trim_sec < 9) ? (trim_sec + 1) : -9;
                blink_state = true;
                blink_cnt = 0;
            }
            if (plus_hold < 250) plus_hold++;
        } else {
            plus_hold = 0;
        }

        /* 3. MINUS Button (-): single step immediately, auto-repeat after ~880 ms */
        if (edit_mode > 0 && (btn_now & 0x04)) {
            if (minus_hold == 0 || (minus_hold >= 55 && ((minus_hold - 55) % 10) == 0)) {
                click();
                if (edit_mode == 1) { hour = (hour == 0) ? 23 : hour - 1; time_edited = true; }
                else if (edit_mode == 2) { min = (min == 0) ? 59 : min - 1; time_edited = true; }
                else if (edit_mode == 3) night_start = (night_start == 0) ? 23 : night_start - 1;
                else if (edit_mode == 4) night_end = (night_end == 0) ? 23 : night_end - 1;
                else if (edit_mode == 5) night_bright = (night_bright > 1) ? (night_bright - 1) : 50;
                else if (edit_mode == 6) trim_sec = (trim_sec > -9) ? (trim_sec - 1) : 9;
                blink_state = true;
                blink_cnt = 0;
            }
            if (minus_hold < 250) minus_hold++;
        } else {
            minus_hold = 0;
        }

        /* 4. ZERO Button:
         * - In any setup screen (edit_mode > 0): immediately save and return to clock
         * - In clock screen (edit_mode == 0): short press toggles colon, long press (1s) resets seconds to 00
         */
        if (edit_mode > 0) {
            if (btn_now & 0x08) {
                delay_ms(20);
                if ((read_buttons_raw() ^ btn_idle) & 0x08) {
                    click();
                    while ((read_buttons_raw() ^ btn_idle) & 0x08);
                    delay_ms(20);
                    if (time_edited) {
                        ds1302_set_time(hour, min, sec);
                        time_edited = false;
                        delay_ms(5);
                    }
                    ds1302_save_settings(colon_enabled, night_start, night_end, night_bright, trim_sec);
                    edit_mode = 0;
                    poll_cnt = 6;
                    zero_hold = 0;
                    zero_long_done = false;
                }
            }
        } else {
            if (btn_now & 0x08) {
                if (zero_hold < 250) zero_hold++;
                if (zero_hold == 62 && !zero_long_done) {
                    zero_long_done = true;
                    beep(5);
                    sec = 0;
                    ds1302_set_time(hour, min, 0);
                    poll_cnt = 6;
                }
            } else {
                if (zero_hold >= 2 && !zero_long_done) {
                    click();
                    colon_enabled = !colon_enabled;
                    ds1302_save_settings(colon_enabled, night_start, night_end, night_bright, trim_sec);
                }
                zero_hold = 0;
                zero_long_done = false;
            }
        }

        /* Display Buffer Preparation */
        bool colon = true;
        uint8_t active_bright = 50;

        if (edit_mode == 0) {
            d0 = (hour >= 10) ? DIGITS[hour / 10] : 0x00;
            d1 = DIGITS[hour % 10];
            d2 = DIGITS[min / 10];
            d3 = DIGITS[min % 10];
            colon = colon_enabled && ((sec % 2) == 0);
            active_bright = is_night_time(hour, night_start, night_end) ? night_bright : 50;
        } else if (edit_mode == 1 || edit_mode == 2) {
            d0 = (hour >= 10) ? DIGITS[hour / 10] : 0x00;
            d1 = DIGITS[hour % 10];
            d2 = DIGITS[min / 10];
            d3 = DIGITS[min % 10];
            if (!blink_state) {
                if (edit_mode == 1) { d0 = 0x00; d1 = 0x00; }
                else { d2 = 0x00; d3 = 0x00; }
            }
        } else if (edit_mode == 3 || edit_mode == 4) {
            d0 = DIGITS[night_start / 10];
            d1 = DIGITS[night_start % 10];
            d2 = DIGITS[night_end / 10];
            d3 = DIGITS[night_end % 10];
            if (!blink_state) {
                if (edit_mode == 3) { d0 = 0x00; d1 = 0x00; }
                else { d2 = 0x00; d3 = 0x00; }
            }
        } else if (edit_mode == 5) {
            /* Night Brightness Menu: "br  1" .. "br 50" */
            d0 = CHAR_B;
            d1 = CHAR_R;
            d2 = (night_bright >= 10) ? DIGITS[night_bright / 10] : 0x00;
            d3 = DIGITS[night_bright % 10];
            colon = false;
            active_bright = night_bright;
        } else {
            /* Daily Drift Trim Menu: "Co  0" .. "Co -9" / "Co  9" */
            uint8_t abs_trim = (trim_sec < 0) ? (uint8_t)(-trim_sec) : (uint8_t)trim_sec;
            d0 = CHAR_C;
            d1 = CHAR_O;
            d2 = (trim_sec < 0) ? CHAR_MINUS : 0x00;
            d3 = DIGITS[abs_trim];
            colon = false;
        }

        display_pwm_frame(d0, d1, d2, d3, colon, active_bright);

        if (++blink_cnt >= 18) {
            blink_cnt = 0;
            blink_state = !blink_state;
        }
    }
}
