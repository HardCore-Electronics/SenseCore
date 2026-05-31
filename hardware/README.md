# SenseCore Hardware

## Overview

SenseCore is a compact, battery-powered multi-sensor AI development board
built around the **ESP32-S3** (dual-core LX7, WiFi + BLE 5), the
**ICM-42688-P** high-performance 6-axis IMU, a **PDM microphone**, a
**BME280** environmental sensor, and a **VEML7700** ambient light sensor.
It is designed for TinyML sensor fusion applications — motion, audio,
environmental, and light — providing on-device inference over wireless
or USB. Key application scenarios include human activity recognition,
robot/drone sensing, and **vibration monitoring for predictive
maintenance** (4kHz+ IMU sampling with temperature-aware anomaly
detection).

Key features:

- ESP32-S3-WROOM-1-N16R8 module (16 MB flash, 8 MB PSRAM)
- TDK InvenSense ICM-42688-P 6-axis IMU (gyroscope + accelerometer, up to 32kHz ODR, FIFO)
- MSM261DGT003 PDM microphone (64 dB SNR)
- Bosch BME280 environmental sensor (temperature, humidity, pressure)
- Vishay VEML7700 ambient light sensor (0–120,000 lux, 16-bit)
- USB-C with CP2102N-A02-GQFN28R USB-UART bridge (driverless) for programming, data, and LiPo charging (500 mA)
- Single-cell LiPo battery support via JST-SH 2-pin connector with MCP73831 charge controller
- 3.3 V regulated supply via AP2112K LDO (600 mA)
- Qwiic / STEMMA QT (JST-SH 4-pin) I2C expansion connector
- 1×4 UART header (2.54 mm) for robot/drone host connection
- WS2812B-2020 addressable RGB status LED
- User and Reset tactile buttons (boot via auto-reset circuit)
- Compact 4-layer PCB

---

## Schematic Block Diagram

```
                            +---------------------+
                            |                     |
   USB-C (J1) ----+----->  | MCP73831 (U3)       |----> VBAT (LiPo)
                   |        | LiPo Charger        |       |
                   |        +---------------------+       |
                   |                                      |
              VBUS |        +---------------------+       |
                   +------> |                     | <-----+
              (via L1,      | AP2112K-3.3 (U4)    |
               C7)          | 3.3V LDO            |
                            +----------+----------+
                                       |
                                     3V3 rail
                                       |
          +------------+---------------+----------------+-----------+
          |            |               |                |           |
  +-------+------+ +--+----------+ +--+----------+ +---+-----+ +--+----------+
  |              | |             | |             | |         | |             |
  | ESP32-S3     | | ICM-42688-P| | MSM261DGT003| | BME280  | | Peripherals |
  | WROOM-1 (U1)| | (U2)       | | (U6)        | | (U7)    | |             |
  |              | |            | |             | |         | | D1 WS2812B  |
  | WiFi/BLE 5  | | 3-axis gyro| | PDM mic     | | Temp    | | D2 Pwr LED  |
  | Dual-core    | | 3-axis acc | | 64 dB SNR   | | Humid   | | SW1 Usr btn |
  | 16MB Flash   | |            | |             | | Press   | | J3 Qwiic    |
  | 8MB PSRAM    | | SPI bus    | | PDM (I2S)   | | I2C     | | J4 UART Hdr |
  |              | |            | |             | |         | |             |
  +------+-------+ +-----+------+ +------+------+ +----+----+ | VEML7700    |
         |               |               |              |     | (U8)        |
         | SPI            |         GPIO38/39            |     | Light sens  |
         +----------------+               |              |     | I2C         |
                                          |              |     +------+------+
   I2C bus (SDA, SCL) ---[R3, R4: 4.7k]--+---+----------+-----------+
                                          |   |
                                       J3 Qwiic

   USB-C (J1) -----> USBLC6-2SC6 (U5) -----> CP2102N (U9) -----> ESP32-S3 UART
                      ESD Protection            USB-UART Bridge

   USB-C CC1/CC2 ---[R1, R2: 5.1k]--- GND   (UFP identification)
```

---

## PCB Specifications

| Parameter                | Value                                  |
|--------------------------|----------------------------------------|
| Dimensions               | 48 mm x 28 mm                          |
| Layer count              | 4                                      |
| Stackup                  | Sig / GND / PWR / Sig                  |
| Thickness                | 1.6 mm                                 |
| Surface finish           | ENIG                                   |
| Solder mask              | Green                                  |
| Silkscreen               | White                                  |
| Outer copper weight      | 1 oz (35 um)                           |
| Inner copper weight      | 0.5 oz (17.5 um)                       |
| Min trace / space        | 6 mil / 4 mil                          |
| Default trace width      | 0.2 mm (8 mil)                         |
| Min via drill            | 0.25 mm (default)                      |
| Design tool              | EasyEDA / LCEDA Pro                    |
| Fabrication target       | JLCPCB                                 |

---

## Manufacturing Notes (JLCPCB)

### PCB Fabrication

- Order as **4-layer board** with the JLCPCB standard 4-layer stackup
  (JLC04161H-7628).
- Select **ENIG** surface finish for reliable soldering of fine-pitch
  components (ICM-42688-P LGA-14, 0402 passives).
- Board outline is simple rectangular; no special routing required.
- Panelisation is not required for prototype quantities; JLCPCB will
  add handling tabs automatically.

### SMT Assembly

- SenseCore is designed for single-side SMT assembly (top side only)
  via JLCPCB's SMT service.
- Through-hole components (J4 pin header) must be hand-soldered
  after SMT assembly.
- Upload the **BOM.csv** and the **pick-and-place CPL** file exported
  from EasyEDA when placing the assembly order.
- Verify LCSC part availability before ordering; substitute equivalent
  parts if any are out of stock (especially the ESP32-S3 module,
  IMU, and BME280, which may have long lead times).
- **Mic sound hole**: Verify the NPTH Ø1.0 mm hole is present under
  U6 (MSM261DGT003) acoustic port — no copper on any layer within
  0.5 mm radius.
- **Light sensor window**: Verify solder mask opening over U8
  (VEML7700) photodiode area — no silkscreen over the aperture.

### Stencil

- Order a **top-side stencil** if hand-assembling; use 0.12 mm
  thickness for 0402 components and fine-pitch ICs.
- Framework stencil (no frame) is sufficient for low-volume runs.

---

## QC Test Procedure Checklist

Perform the following checks on each assembled board before firmware
programming.

### Visual Inspection

- [ ] All components present and correctly oriented (check IC pin-1
      markers, LED polarity, connector keying).
- [ ] No solder bridges on fine-pitch ICs (U1, U2, U5, U7, U9).
- [ ] No tombstoned or misaligned 0402 passives.
- [ ] USB-C connector flush and level with board edge.
- [ ] J4 pin header straight and fully seated.
- [ ] U6 (mic) centered over sound hole — acoustic port aligned.
- [ ] U8 (VEML7700) optical window clear — no solder paste or flux residue.

### Power-On Test (before firmware)

- [ ] Connect USB-C cable; measure VBUS at test point: expect 5.0 V
      +/- 0.25 V.
- [ ] Measure 3V3 rail at test point or LDO output pin: expect 3.30 V
      +/- 0.05 V.
- [ ] Verify quiescent current draw is < 50 mA with no firmware loaded
      (ESP32-S3 in reset/boot-loop is acceptable).
- [ ] Power LED (D2) illuminates green.
- [ ] No components hot to touch after 30 seconds.

### Battery Charging Test

- [ ] Connect a known-good LiPo cell (3.7 V, >= 250 mAh) to J2 (JST-SH).
- [ ] With USB-C connected, verify MCP73831 STAT pin behaviour:
      - Charging: STAT low (LED or test point).
      - Charge complete: STAT high-Z.
- [ ] Measure charge current at PROG resistor (R5): expect ~500 mA
      (V_PROG / R5 = 1.0 V / 2.0 kohm).
- [ ] Disconnect USB; verify board runs from battery (3V3 rail stable).

### USB Connectivity Test

- [ ] Connect to PC via USB-C; device should enumerate as
      CP2102 USB-UART (VID 0x10C4, PID 0xEA60) serial port.
- [ ] Hold BOOT and press RESET (SW2); device should enter
      download mode (serial bootloader via CP2102).
- [ ] Flash a basic "hello world" firmware via `esptool.py` or
      `idf.py flash` and verify serial output.

### IMU Communication Test

- [ ] After flashing test firmware, read ICM-42688-P WHO_AM_I register
      (0x75): expect 0x47.
- [ ] Read accelerometer and gyroscope data registers; verify non-zero,
      plausible values at rest (accel ~ 1 g on one axis, gyro ~ 0).
- [ ] Tap the board; verify accelerometer spikes in data log.

### Peripheral Tests

- [ ] WS2812B (D1): firmware sets RGB colour; verify LED lights up in
      correct colour sequence (red, green, blue).
- [ ] User button (SW1): press and verify GPIO interrupt / state change
      in firmware serial log.
- [ ] Qwiic connector (J3): attach a known I2C device; scan I2C bus
      and verify device address detected.
- [ ] J4 UART header: verify continuity from header pins to
      corresponding CP2102 TX/RX pads using multimeter.

### On-Board Sensor Tests

- [ ] BME280 (U7): I2C scan detects address 0x76. Read temperature,
      humidity, and pressure — verify plausible values at room conditions
      (temp ~20–30°C, humidity ~30–70%, pressure ~950–1050 hPa).
- [ ] VEML7700 (U8): I2C scan detects address 0x10. Read ambient light
      — verify non-zero in lit room, near-zero when sensor covered.
- [ ] PDM Microphone (U6): Run PDM capture test at 16 kHz sample rate.
      Verify non-silent audio data. Clap or snap near board — verify
      amplitude spike in captured samples.

### Wireless Test

- [ ] Flash WiFi scan example; verify access points are detected.
- [ ] Flash BLE advertise example; verify device visible on phone BLE
      scanner.
- [ ] Check antenna performance: RSSI at 1 m should be > -50 dBm
      (approximate, environment-dependent).

### Final Sign-Off

- [ ] Board serial number / date code recorded.
- [ ] All tests above pass.
- [ ] Board placed in ESD-safe packaging for storage or shipment.
