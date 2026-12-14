# Custom Firmware for HE056 HIYEH Retro LED Filament Clock

![HE056 DIY clock](pic/clock.png)<br>
Open-source replacement firmware for the **HE056 HIYEH** 4-digit LED filament clock kit built around the **STC8G1K08** microcontroller, **DS1302** RTC, and **4 × SN74HC595N** shift registers.

## Why?

After assembling this DIY clock kit, it turned out to have two separate issues that made it unusable out of the box:

1. **Stock Firmware Limitations:** The pre-flashed stock firmware for the STC8G1K08 contained unnecessary and unwanted clutter functions (such as an alarm, date, and day-of-the-week display) while lacking a night mode. Because STC8G microcontrollers have hardware read-out protection enabled at the silicon level, dumping and patching the original binary was impossible, so a clean-room replacement firmware was written from scratch.
2. **Crystal Overtone Oscillation (Clock Running 10× Too Fast):** Even with custom firmware reading time directly from the DS1302, the 32.768 kHz watch crystal on the PCB lacked external load capacitance and tended to lock onto a ~10× overtone harmonic (~327 kHz)—causing the clock to run exactly 10 times too fast (counting a full minute every 6 seconds) whenever an oscilloscope probe wasn't touching it. Soldering a 22 pF ceramic capacitor between DS1302 Pin 3 (X2) and Pin 4 (GND) stabilized the oscillator at its fundamental 32.768 kHz frequency.

---

## Features
- **Accurate 24-hour timekeeping** driven directly by the external **DS1302** RTC with leading-zero suppression on hours (`0:00` – `9:59`).
- **Scheduled Night Mode** with smooth **50-step software PWM dimming** (`1` = 2% duty cycle up to `50` = 100%).
- **Daily Digital Drift Compensation** (`-9` to `+9` seconds per day, applied automatically at `03:00`).
- **Non-volatile Settings Storage** using the DS1302 battery-backed User RAM (powered by the onboard **CR2032** coin cell).
- **Clean Tactile Feedback** with short 2 ms piezo clicks.

---

## Hardware Compatibility & Pinout

### Target Board
- **PCB Marking:** `HE056 HIYEH`
- **MCU:** `STC8G1K08` in **SOP-16** package (pinout variant with `P3.0/RxD` on Pin 9 and `P3.1/TxD` on Pin 10)
- **RTC:** `DS1302` with `32.768 kHz` crystal, `CR2032` backup battery, and a `22 pF` load capacitor from Pin 3 (`X2`) to `GND`
- **Display:** 4 × 7-segment LED filaments driven by `4 × SN74HC595N` (`OE` tied to `GND`)

### MCU Pin Mapping (SOP-16)

| SOP-16 Pin | STC Port | Function |
| :--- | :--- | :--- |
| **1** | `P1.0` | Button 1 (`Mode` / Menu) |
| **2** | `P1.1` | Button 2 (`+` / Increment) |
| **3** | `P1.6` | Button 3 (`-` / Decrement) |
| **4** | `P1.7` | Button 4 (`Zero` / Colon Toggle) |
| **5** | `P5.4` | Piezo Buzzer via PNP `S8550` (Active Low) |
| **6** | `VCC` | `+5V` Power Supply |
| **7** | `P5.5` | Unused |
| **8** | `GND` | Ground |
| **9** | `P3.0` | UART `RxD` (Flashing) |
| **10** | `P3.1` | UART `TxD` (Flashing) |
| **11** | `P3.2` | `74HC595` Pin 11 (`SH_CP` / Shift Clock) |
| **12** | `P3.3` | `DS1302` Pin 5 (`RST` / CE) |
| **13** | `P3.4` | `74HC595` Pin 14 (`DS` / Serial Data) |
| **14** | `P3.5` | `DS1302` Pin 6 (`I/O` / Data) |
| **15** | `P3.6` | `DS1302` Pin 7 (`SCLK` / Serial Clock) |
| **16** | `P3.7` | `74HC595` Pin 12 (`ST_CP` / Storage Latch) |

---

## Building & Flashing

### Prerequisites
Install **SDCC** (Small Device C Compiler) and **stcgal**:
- **macOS (Homebrew):**
  ```bash
  brew install sdcc
  pipx install stcgal
  ```
- **Linux (Debian/Ubuntu):**
  ```bash
  sudo apt install sdcc python3-pip
  pip3 install stcgal
  ```

### Compile
Build `clock.hex` (automatically packs `.ihx` via `packihx`):
```bash
make clean && make
```

### Flash via USB-TTL
1. Connect a 5V USB-TTL adapter (`TX` -> Pin 9 `P3.0`, `RX` -> Pin 10 `P3.1`, `GND` -> Pin 8). Leave Pin 6 (`VCC`) disconnected.
2. Start `stcgal` at `11.0592 MHz`:
   ```bash
   make flash
   # Or directly:
   stcgal -P stc8g -p /dev/cu.usbserial-110 -b 2400 -t 11059 clock.hex
   ```
3. When `Waiting for MCU, please cycle power:` appears, connect `+5V` to Pin 6 (`VCC`).

---

## User Manual & Operating Modes

### Normal Clock Mode
- Displays current time (`H:MM` or `HH:MM`) with a 1 Hz blinking colon separator.
- Automatically switches between **100% daytime brightness** and **Night Mode brightness** based on the configured schedule.

### Button Controls
1. **Button 1 (`Mode`):** Cycles through configuration screens and saves all settings upon returning to Normal Clock Mode:
   - **Step 1 — Set Hours:** Left digits blink. Use `+` / `-` to adjust (`0`–`23`).
   - **Step 2 — Set Minutes:** Right digits blink. Use `+` / `-` to adjust (`00`–`59`).
   - **Step 3 — Night Mode Start Hour:** Left digits blink (`00`–`23`).
   - **Step 4 — Night Mode End Hour:** Right digits blink (`00`–`23`). *(Note: If Start Hour == End Hour, Night Mode is disabled.)*
   - **Step 5 — Night Brightness (`br`):** Displays `br  1` to `br 50` (2% to 100% duty cycle) with live brightness preview.
   - **Step 6 — Daily Drift Trim (`Co`):** Displays `Co  0` (`-9` to `9` seconds/day). Negative values show a minus sign (`Co -5`).
   - **Step 7 — Save & Exit:** Writes time and settings to DS1302 battery-backed RAM.
2. **Button 2 (`+`):** Increments the active value. Holding for > 0.88 s triggers smooth auto-repeat.
3. **Button 3 (`-`):** Decrements the active value. Holding for > 0.88 s triggers smooth auto-repeat.
4. **Button 4 (`Zero`):**
   - **Short press:** Toggles the blinking seconds colon ON/OFF (saved in DS1302 RAM).
   - **Long press (1 second):** Resets seconds to `00` immediately for accurate time synchronization.
