# SenseCore Hardware

## Overview

SenseCore is a compact, battery-powered motion-sensing development board
built around the **ESP32-S3** (dual-core LX7, WiFi + BLE 5) and the
**ICM-42688-P** high-performance 6-axis IMU.  It is designed for wearable
and embedded motion-capture applications, providing low-latency inertial
data over wireless or USB.

Key features:

- ESP32-S3-WROOM-1-N16R8 module (16 MB flash, 8 MB PSRAM)
- TDK InvenSense ICM-42688-P 6-axis IMU (gyroscope + accelerometer)
- USB-C for programming, data, and LiPo charging (500 mA)
- Single-cell LiPo battery support with MCP73831 charge controller
- 3.3 V regulated supply via AP2112K LDO (600 mA)
- Qwiic / STEMMA QT (JST SH 4-pin) I2C expansion connector
- WS2812B-2020 addressable RGB status LED
- User, Boot, and Reset tactile buttons
- 2x16 breakout pin headers exposing all remaining ESP32-S3 GPIOs
- Compact 4-layer PCB: 51 mm x 23 mm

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
                   +-------------------+-------------------+
                   |                   |                   |
        +----------+-------+  +-------+--------+  +-------+-------+
        |                  |  |                |  |               |
        | ESP32-S3-WROOM-1 |  | ICM-42688-P   |  | Peripherals   |
        | (U1)             |  | (U2)           |  |               |
        |                  |  |                |  | D1  WS2812B   |
        | WiFi / BLE 5     |  | 3-axis gyro   |  | D2  Power LED |
        | Dual-core LX7    |  | 3-axis accel   |  | SW1 User btn  |
        | 16MB Flash       |  |                |  | J3  Qwiic I2C |
        | 8MB PSRAM        |  | SPI / I2C      |  | H1,H2 Headers |
        |                  |  |                |  |               |
        +------+-----------+  +-------+--------+  +---------------+
               |                      |
               | SPI bus (or I2C)     |
               +----------------------+

   USB-C (J1) -----> USBLC6-2SC6 (U5) -----> ESP32-S3 USB D+/D-
                      ESD Protection

   USB-C CC1/CC2 ---[R1, R2: 5.1k]--- GND   (UFP identification)

   I2C bus (SDA, SCL) ---[R3, R4: 4.7k pull-up to 3V3]--- J3 (Qwiic)
```

---

## PCB Specifications

| Parameter                | Value                                  |
|--------------------------|----------------------------------------|
| Dimensions               | 51 mm x 23 mm                          |
| Layer count              | 4                                      |
| Stackup                  | Sig / GND / PWR / Sig                  |
| Thickness                | 1.6 mm                                 |
| Surface finish           | ENIG                                   |
| Solder mask              | Green                                  |
| Silkscreen               | White                                  |
| Outer copper weight      | 1 oz (35 um)                           |
| Inner copper weight      | 0.5 oz (17.5 um)                       |
| Min trace / space        | 5 mil / 5 mil                          |
| Min via drill            | 0.3 mm                                 |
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
- Through-hole components (J2 JST PH, H1/H2 pin headers) must be
  hand-soldered after SMT assembly.
- Upload the **BOM.csv** and the **pick-and-place CPL** file exported
  from EasyEDA when placing the assembly order.
- Verify LCSC part availability before ordering; substitute equivalent
  parts if any are out of stock (especially the ESP32-S3 module and
  IMU, which may have long lead times).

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
- [ ] No solder bridges on fine-pitch ICs (U1, U2, U5).
- [ ] No tombstoned or misaligned 0402 passives.
- [ ] USB-C connector flush and level with board edge.
- [ ] Pin headers straight and fully seated.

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

- [ ] Connect a known-good LiPo cell (3.7 V, >= 500 mAh) to J2.
- [ ] With USB-C connected, verify MCP73831 STAT pin behaviour:
      - Charging: STAT low (LED or test point).
      - Charge complete: STAT high-Z.
- [ ] Measure charge current at PROG resistor (R5): expect ~500 mA
      (V_PROG / R5 = 1.0 V / 2.0 kohm).
- [ ] Disconnect USB; verify board runs from battery (3V3 rail stable).

### USB Connectivity Test

- [ ] Connect to PC via USB-C; device should enumerate as
      ESP32-S3 USB-JTAG/Serial (VID 0x303A, PID 0x1001) or
      CDC-ACM depending on boot mode.
- [ ] Hold BOOT (SW2) and press RESET (SW3); device should enter
      download mode (USB DFU or serial bootloader).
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
- [ ] Qwiic connector (J3): attach a known I2C device (e.g., BME280
      breakout); scan I2C bus and verify device address detected.
- [ ] Pin headers (H1, H2): spot-check continuity from header pin to
      corresponding ESP32-S3 GPIO pad using multimeter.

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
