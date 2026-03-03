# Hardware Reference

This document provides a comprehensive technical reference for the SenseCore development
board, including specifications, pinout, power management, and expansion options.

---

## Full Specifications

| Parameter | Value |
|-----------|-------|
| **MCU** | ESP32-S3-WROOM-1 (N16R8) |
| **CPU** | Dual-core Xtensa LX7, up to 240 MHz |
| **Flash** | 16 MB Quad SPI |
| **PSRAM** | 8 MB Octal SPI |
| **WiFi** | 802.11 b/g/n, 2.4 GHz |
| **Bluetooth** | BLE 5.0 (LE only) |
| **IMU** | TDK InvenSense ICM-42688-P |
| **IMU Interface** | SPI (up to 24 MHz) |
| **Accel Range** | +/-2g, +/-4g, +/-8g, +/-16g (configurable) |
| **Gyro Range** | +/-250, +/-500, +/-1000, +/-2000 dps (configurable) |
| **Max ODR** | 32 kHz (accel), 32 kHz (gyro) |
| **RGB LED** | WS2812B (1x, on GPIO48) |
| **User Button** | 1x tactile (GPIO0) |
| **USB** | USB-C, native ESP32-S3 USB (CDC + JTAG) |
| **Expansion** | Qwiic / STEMMA QT (I2C, 3.3V) |
| **LiPo Charger** | MCP73831, 500 mA charge current |
| **Voltage Regulator** | AP2112K-3.3, 600 mA output |
| **Input Voltage** | 5V (USB) or 3.7V (LiPo) |
| **Logic Level** | 3.3V |
| **Board Size** | 51 x 23 mm (Feather form factor) |
| **Weight** | ~5 g (without battery) |
| **Operating Temp** | -20 C to +85 C |
| **Mounting** | 2x M2.5 holes, Feather-compatible spacing |

---

## Pinout Diagram

```
                        SenseCore Pinout
                    (Top View, USB-C at top)

                         USB-C Port
                     +---[  USB  ]---+
                     |               |
              RST  --| 1          28 |-- BAT
              3V3  --| 2          27 |-- EN
              GND  --| 3          26 |-- USB (5V)
              A0/GPIO1  --| 4     25 |-- GND
              A1/GPIO2  --| 5     24 |-- GPIO21/SCL [Qwiic]
              A2/GPIO3  --| 6     23 |-- GPIO20/SDA [Qwiic]
              A3/GPIO4  --| 7     22 |-- GPIO19/MISO [IMU]
              A4/GPIO5  --| 8     21 |-- GPIO18/MOSI [IMU]
              A5/GPIO6  --| 9     20 |-- GPIO17/SCK  [IMU]
             GPIO7  --| 10         19 |-- GPIO16/IMU_CS
             GPIO8  --| 11         18 |-- GPIO15/IMU_INT1
             GPIO9  --| 12         17 |-- GPIO14
            GPIO10  --| 13         16 |-- GPIO13
            GPIO11  --| 14         15 |-- GPIO12
                     |               |
                     | [BTN]  [LED]  |
                     | GPIO0  GPIO48 |
                     +-------+-------+
                             |
                          [Qwiic]
                        JST-SH 4pin

    BTN  = User button (active LOW, internal pull-up)
    LED  = WS2812B RGB LED
    Qwiic = I2C (SDA=GPIO20, SCL=GPIO21, 3.3V, GND)
```

### Pin Function Summary

| GPIO | Primary Function | Alternate | Notes |
|------|-----------------|-----------|-------|
| 0 | User Button | BOOT | Active LOW, internal pull-up |
| 1 | A0 (ADC1_CH0) | GPIO | Analog input |
| 2 | A1 (ADC1_CH1) | GPIO | Analog input |
| 3 | A2 (ADC1_CH2) | GPIO | Analog input |
| 4 | A3 (ADC1_CH3) | GPIO | Analog input |
| 5 | A4 (ADC1_CH4) | GPIO | Analog input |
| 6 | A5 (ADC1_CH5) | GPIO | Analog input |
| 7-14 | Digital GPIO | Various | General purpose |
| 15 | IMU_INT1 | GPIO | ICM-42688-P interrupt output |
| 16 | IMU_CS | GPIO | SPI chip select for IMU |
| 17 | SCK | SPI | SPI clock (IMU bus) |
| 18 | MOSI | SPI | SPI data out (IMU bus) |
| 19 | MISO | SPI | SPI data in (IMU bus) |
| 20 | SDA | I2C | Qwiic / STEMMA QT data |
| 21 | SCL | I2C | Qwiic / STEMMA QT clock |
| 48 | WS2812B | GPIO | RGB LED data line |

> **Note:** GPIO0 also functions as the BOOT select pin. Holding it LOW during reset
> enters the ROM bootloader for recovery flashing.

---

## Schematic Block Descriptions

### ESP32-S3-WROOM-1 (N16R8)

The core of SenseCore is the ESP32-S3-WROOM-1 module with 16 MB of Quad SPI flash and
8 MB of Octal PSRAM. The module integrates the RF front-end, crystal oscillator, and
antenna within a shielded package.

Key connections:
- **Power:** 3.3V from AP2112K regulator, 100nF + 10uF decoupling
- **USB:** GPIO19 (D-) and GPIO20 (D+) routed to USB-C connector (native USB mode)
- **SPI bus:** GPIO17 (SCK), GPIO18 (MOSI), GPIO19 (MISO), GPIO16 (CS) to ICM-42688-P
- **I2C bus:** GPIO20 (SDA), GPIO21 (SCL) to Qwiic connector with 4.7k pull-ups
- **Boot/Reset:** GPIO0 to user button, EN pin to reset button via RC filter

### USB-C with ESD Protection

The USB-C connector provides both power input and data connectivity.

```
USB-C Connector                    ESD Protection
 +--------+        CC resistors      (TPD2E2U06)
 | VBUS   |---+--- 5.1k to GND ----[  TVS  ]--- USB_D+
 | D+     |---|                 ----[  TVS  ]--- USB_D-
 | D-     |---|
 | GND    |---+
 +--------+
```

- **CC1/CC2:** 5.1k resistors to GND (device mode identification)
- **ESD:** TPD2E2U06 dual-channel TVS diode on D+/D-
- **VBUS:** Direct to MCP73831 charger input and AP2112K regulator input via Schottky
  OR-ing diode

### Power Section

#### LiPo Charger: MCP73831

| Parameter | Value |
|-----------|-------|
| Charge voltage | 4.2V |
| Charge current | 500 mA (set by 2k RPROG resistor) |
| Charge indicator | Red LED (CHG) on STAT pin |
| Preconditioning | 10% of Icharge below 2.8V |
| Input | USB VBUS (5V) |

#### Voltage Regulator: AP2112K-3.3

| Parameter | Value |
|-----------|-------|
| Output voltage | 3.3V +/- 1.5% |
| Max output current | 600 mA |
| Dropout voltage | 250 mV typical at 600 mA |
| Quiescent current | 55 uA typical |
| Input | Higher of VBUS or VBAT via Schottky OR |

```
  USB VBUS (5V) ----[Schottky]---+--- AP2112K --- 3.3V
                                 |
  LiPo (3.7-4.2V) --[Schottky]--+
                        |
                   MCP73831 (charger)
                        |
                    LiPo Battery
```

### IMU: ICM-42688-P via SPI

The ICM-42688-P is connected to the ESP32-S3 via a dedicated SPI bus.

```
ESP32-S3                 ICM-42688-P
  GPIO17 (SCK)  -------> SCLK
  GPIO18 (MOSI) -------> SDI
  GPIO19 (MISO) <------- SDO
  GPIO16 (CS)   -------> CS (active LOW)
  GPIO15        <------- INT1 (configurable polarity)
  3.3V          -------> VDD, VDDIO
  GND           -------> GND
```

- 100nF decoupling on VDD and VDDIO
- 10nF on REGOUT (internal regulator output)
- SPI clock: up to 24 MHz supported, default firmware uses 8 MHz

### Qwiic / STEMMA QT I2C

The JST-SH 4-pin Qwiic connector provides plug-and-play I2C expansion.

| Pin | Signal | Color (Qwiic standard) |
|-----|--------|----------------------|
| 1 | GND | Black |
| 2 | 3.3V | Red |
| 3 | SDA | Blue |
| 4 | SCL | Yellow |

- 4.7k pull-up resistors on SDA and SCL to 3.3V
- Bus speed: 100 kHz (standard) or 400 kHz (fast mode)
- Maximum cable length: ~50 cm at 400 kHz

### WS2812B RGB LED

A single WS2812B addressable LED is connected to GPIO48 through a 330-ohm series
resistor. The LED is powered from 3.3V (the WS2812B operates down to 3.3V though
colors may shift slightly compared to 5V operation).

### Buttons

| Button | GPIO | Function | Electrical |
|--------|------|----------|-----------|
| RESET | EN | Hardware reset | RC debounce to EN pin |
| USER/BOOT | GPIO0 | User input / bootloader entry | Active LOW, 10k internal pull-up |

---

## Power Management

### USB Power

When connected via USB, VBUS (5V) powers the AP2112K regulator directly and
simultaneously charges a connected LiPo battery through the MCP73831.

### Battery Power

SenseCore accepts a single-cell 3.7V LiPo battery via the JST-PH 2-pin connector
(standard Adafruit LiPo pinout). The battery voltage is passed through a Schottky
diode to the AP2112K regulator.

> **Warning:** Observe correct polarity when connecting a LiPo battery. Reversed
> polarity will damage the board.

### Power Consumption Estimates

| Mode | Current (3.3V) | Notes |
|------|---------------|-------|
| Active, WiFi TX | ~240 mA peak | WiFi transmit bursts |
| Active, BLE connected | ~80 mA | Continuous BLE connection |
| Active, inference running | ~70 mA | IMU streaming + NN inference |
| IMU streaming only | ~45 mA | No wireless, no inference |
| Light sleep | ~2 mA | Periodic wake-up possible |
| Deep sleep | ~10 uA | RTC memory retained |

### Battery Life Estimates

| Battery | Inference + BLE | Inference only | Deep sleep |
|---------|----------------|----------------|------------|
| 400 mAh | ~5 hours | ~6.5 hours | ~1,600 hours |
| 1000 mAh | ~12.5 hours | ~16 hours | ~4,000 hours |

---

## ICM-42688-P Inertial Measurement Unit

### Why ICM-42688-P?

The ICM-42688-P was selected for SenseCore for the following reasons:

1. **Low noise:** 70 ug/rtHz accelerometer noise density (best-in-class for consumer
   IMUs), enabling detection of subtle motions.
2. **High ODR:** Up to 32 kHz output data rate for both accelerometer and gyroscope,
   essential for high-frequency vibration analysis.
3. **SPI support:** Full 24 MHz SPI for fast, deterministic data reads -- critical for
   real-time ML inference pipelines.
4. **Hardware FIFO:** 2 KB FIFO buffer reduces MCU interrupt load and prevents data loss.
5. **Programmable filters:** Built-in low-pass and notch filters for signal conditioning
   without software overhead.
6. **Wide range:** +/-16g accelerometer and +/-2000 dps gyroscope cover everything from
   gentle hand gestures to industrial vibration.
7. **Small package:** 2.5 x 3.0 x 0.91 mm LGA fits within the Feather form factor.

### Key Specifications

| Parameter | Value |
|-----------|-------|
| Accel ranges | +/-2g, +/-4g, +/-8g, +/-16g |
| Gyro ranges | +/-250, +/-500, +/-1000, +/-2000 dps |
| Accel noise density | 70 ug/rtHz (low-noise mode) |
| Gyro noise density | 3.8 mdps/rtHz |
| Accel ODR | 1.5625 Hz to 32 kHz |
| Gyro ODR | 12.5 Hz to 32 kHz |
| FIFO size | 2 KB (512 bytes usable in most configs) |
| Temperature sensor | Yes, integrated |
| Supply voltage | 1.71V to 3.6V |
| Current (6-axis, 1kHz) | ~0.96 mA |

### Register Reference Highlights

The SenseCore firmware provides a high-level driver, but for advanced use, key register
banks are:

| Register | Address (Bank 0) | Description |
|----------|-----------------|-------------|
| DEVICE_CONFIG | 0x11 | Soft reset, SPI mode |
| INT_CONFIG | 0x14 | Interrupt configuration |
| FIFO_CONFIG | 0x16 | FIFO mode selection |
| ACCEL_DATA_X1 | 0x1F | Accel X high byte |
| GYRO_DATA_X1 | 0x25 | Gyro X high byte |
| TEMP_DATA1 | 0x1D | Temperature high byte |
| PWR_MGMT0 | 0x4E | Accel/Gyro power modes |
| ACCEL_CONFIG0 | 0x50 | Accel range + ODR |
| GYRO_CONFIG0 | 0x4F | Gyro range + ODR |
| WHO_AM_I | 0x75 | Device ID (0x47) |

See the [TDK ICM-42688-P datasheet](https://invensense.tdk.com/products/motion-tracking/6-axis/icm-42688-p/)
for the complete register map.

---

## Qwiic Expansion

The Qwiic connector allows you to add sensors and actuators without soldering. Popular
compatible modules include:

| Module | Function | I2C Address | Notes |
|--------|----------|-------------|-------|
| BME280 | Temp, humidity, pressure | 0x76 / 0x77 | Environmental sensing |
| VL53L1X | Time-of-flight distance | 0x29 | Up to 4m range |
| MAX30102 | Heart rate, SpO2 | 0x57 | Pulse oximetry |
| APDS-9960 | Gesture, color, proximity | 0x39 | Optical gesture detection |
| MPU-6050 | Secondary IMU | 0x68 / 0x69 | Multi-point motion |
| SSD1306 | 128x64 OLED display | 0x3C / 0x3D | Visual feedback |
| NAU7802 | Load cell ADC | 0x2A | Weight/force measurement |

See [Expanding with Qwiic](06_Expanding_with_Qwiic.md) for detailed usage guides.

---

## Mechanical Specifications

### Dimensions

```
    51.0 mm
  +--------------------------------------------------+
  |  (M2.5)                              (M2.5)      |  23.0 mm
  |  O                                      O        |
  |                                                   |
  +--------------------------------------------------+
     ^                                         ^
     2.5 mm from edge                   2.5 mm from edge

  Hole spacing: 46.0 mm x 18.0 mm (Feather standard)
  Hole diameter: 2.5 mm
  Board thickness: 1.6 mm (standard FR4)
  Component height (top): 3.5 mm max (ESP32-S3 module)
  Component height (bottom): 1.5 mm max (JST connectors)
  Total height with headers: ~11 mm
```

### Feather Compatibility

SenseCore follows the [Adafruit Feather specification](https://learn.adafruit.com/adafruit-feather/feather-specification):

- 51 x 23 mm board outline
- 2x 16-pin headers at 0.9" (22.86 mm) spacing
- Standard Feather power pins (BAT, EN, USB, 3V3, GND)
- Compatible with Feather Wings and stacking headers

> **Note:** While the board outline and header positions are Feather-compatible, the GPIO
> assignments differ from Adafruit Feather ESP32-S3 boards. Check pin mappings before
> using Feather Wings designed for specific GPIO assignments.

### Recommended Enclosures

- **3D printed:** STL files available in [Design Files](07_Design_Files.md)
- **Off-the-shelf:** Any Feather-compatible enclosure (e.g., Adafruit Feather case)
- **Wristband mount:** The two M2.5 holes allow attachment to a 20 mm watch-style strap
  bracket (STL included in design files)

---

## Design Files

Schematic, BOM, Gerber files, and 3D models are available in the
[Design Files](07_Design_Files.md) section.

---

*SenseCore Documentation -- Hardware Reference*
