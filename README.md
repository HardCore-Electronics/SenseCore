<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/logo/sensecore-logo-white.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/logo/sensecore-logo.svg">
    <img alt="SenseCore Logo" src="assets/logo/sensecore-logo.svg" width="280">
  </picture>
</p>

<h1 align="center">SenseCore</h1>
<h3 align="center">ESP32-S3 Motion AI Edge Dev Kit</h3>

<p align="center">
  IMU-centric TinyML platform for gesture recognition, activity classification,<br>
  and motion anomaly detection — all running on-device at the edge.
</p>

<p align="center">
  <a href="#quick-start">Quick Start</a> &middot;
  <a href="#features">Features</a> &middot;
  <a href="docs/">Documentation</a> &middot;
  <a href="#pinout">Pinout</a> &middot;
  <a href="#license">License</a>
</p>

---

## Why SenseCore?

Most TinyML dev boards treat motion as an afterthought — a bonus sensor tacked onto a general-purpose platform. **SenseCore flips that.** The entire board is architected around a high-performance 6-axis IMU connected over a dedicated SPI bus, with interrupt lines routed for real-time inference, a user button for data collection, and an RGB LED for immediate visual feedback. Plug in USB-C, flash the demo firmware, and you are classifying gestures in under 60 seconds.

---

## Features

| Specification        | Detail                                                     |
| -------------------- | ---------------------------------------------------------- |
| **MCU**              | ESP32-S3-WROOM-1 N16R8 (dual-core 240 MHz, 16 MB Flash, 8 MB PSRAM) |
| **IMU**              | TDK ICM-42688-P 6-axis (accel + gyro), SPI @ 8 MHz        |
| **Connectivity**     | Wi-Fi 802.11 b/g/n, Bluetooth 5.0 LE                      |
| **USB**              | USB-C (native USB via ESP32-S3 USB-OTG)                    |
| **Expansion**        | Qwiic / STEMMA QT I2C connector (3.3 V)                   |
| **User Interface**   | WS2812B RGB LED, tactile user button                       |
| **Form Factor**      | Adafruit Feather-compatible, 51 x 23 mm                    |
| **Power**            | USB-C 5 V, LiPo battery connector w/ on-board charging     |
| **Inference Engine** | TensorFlow Lite Micro / Edge Impulse compatible            |
| **IMU Interrupts**   | Dual interrupt lines (INT1, INT2) for FIFO watermark & data-ready |

---

## Quick Start

> **Time to first inference: ~60 seconds.**

1. **Plug in** the board via USB-C.
2. **Open a serial monitor** at 115200 baud (Arduino IDE, PlatformIO, or `idf.py monitor`).
3. The on-board **gesture demo** starts automatically — wave, tap, or rotate the board.
4. Watch the **WS2812B LED** change color for each recognized gesture, and see inference results stream over serial.

For full setup, build instructions, and model training guides, see the [Getting Started Guide](docs/getting-started.md).

---

## Pinout

```
                         ┌──────────────────────┐
                         │      USB-C            │
                         │   ┌──────────┐        │
                         │   │          │        │
                         └───┤          ├────────┘
                             └──────────┘
         Left (top→bottom)                Right (top→bottom)
        ┌─────────────────┐              ┌─────────────────────┐
        │ RST             │              │              BAT    │
        │ 3V3             │              │               EN    │
        │ AREF            │              │              USB    │
        │ GND             │              │  13 (IMU_INT1)      │
        │ A0  (GPIO1)     │              │  12 (IMU_INT2)      │
        │ A1  (GPIO2)     │              │  11 (SPI_MOSI→IMU)  │
        │ A2  (GPIO3)     │              │  10 (SPI_MISO→IMU)  │
        │ A3  (GPIO4)     │              │   9 (SPI_SCK→IMU)   │
        │ A4  (GPIO5/SDA) │   SenseCore  │   6 (SPI_CS→IMU)   │
        │ A5  (GPIO6/SCL) │   51x23mm    │   5 (USER_BTN)     │
        │ SCK (GPIO7)     │              │  TX (GPIO43)        │
        │ MOSI(GPIO8)     │              │  RX (GPIO44)        │
        │ MISO(GPIO9)     │              │  WS2812 (GPIO48)    │
        └─────────────────┘              └─────────────────────┘
```

**Key signal routing:**

- **SPI bus** (GPIO 6, 9, 10, 11) is dedicated to the ICM-42688-P IMU.
- **IMU_INT1** (GPIO 13) — configurable for FIFO watermark, data-ready, or wake-on-motion.
- **IMU_INT2** (GPIO 12) — secondary interrupt for tap detection or overflow.
- **I2C** (GPIO 5 SDA, GPIO 6 SCL) is broken out to the Qwiic connector for expansion.
- **WS2812B** data on GPIO 48 — single-wire addressable RGB LED.
- **USER_BTN** on GPIO 5 — use for data capture triggers, mode switching, or inference control.

---

## Documentation

| Document                                              | Description                              |
| ----------------------------------------------------- | ---------------------------------------- |
| [Getting Started](docs/getting-started.md)            | First-run setup, flashing, serial demo   |
| [Hardware Design Guide](docs/hardware-design.md)      | Schematic walkthrough, layout notes      |
| [Firmware Architecture](docs/firmware-architecture.md)| Code structure, SPI driver, inference pipeline |
| [Model Training Guide](docs/model-training.md)        | Data collection, Edge Impulse / TFLite workflow |
| [API Reference](docs/api-reference.md)                | Public API for sensor reads & inference  |
| [BOM & Sourcing](docs/bom.md)                         | Full bill of materials, sourcing links   |

---

## Repository Structure

```
SenseCore/
├── assets/              Logos, images, and media
├── docs/                Project documentation (CC-BY-SA-4.0)
├── firmware/            ESP-IDF / Arduino firmware source (MIT)
├── hardware/            KiCad schematics, PCB layout, Gerbers (CERN-OHL-S-2.0)
├── models/              Pre-trained TFLite models and training scripts
├── LICENSE              Combined license file
└── README.md            This file
```

---

## Bill of Materials (Summary)

| Component              | Part Number         | Unit Cost (qty 500) |
| ---------------------- | ------------------- | ------------------- |
| ESP32-S3-WROOM-1 N16R8 | ESP32-S3-WROOM-1-N16R8 | $3.20           |
| ICM-42688-P            | TDK ICM-42688-P     | $1.85               |
| USB-C Connector        | Various              | $0.30               |
| WS2812B                | Worldsemi WS2812B   | $0.08               |
| Qwiic Connector        | JST SH 4-pin        | $0.15               |
| LiPo Charger IC        | MCP73831             | $0.45               |
| Voltage Regulator      | AP2112K-3.3          | $0.25               |
| Passives, PCB, misc    | —                    | $1.52               |
| **Total**              |                      | **~$7.80**          |

> **Estimated retail price: $24.99** — making SenseCore one of the most accessible motion-AI dev kits on the market.

Full BOM with supplier links: [docs/bom.md](docs/bom.md)

---

## License

SenseCore uses a **tri-license model** to respect the different natures of hardware, software, and documentation:

| Component       | License                                                          |
| --------------- | ---------------------------------------------------------------- |
| **Hardware**    | [CERN Open Hardware Licence v2 — Strongly Reciprocal (CERN-OHL-S-2.0)](https://ohwr.org/cern_ohl_s_v2.txt) |
| **Firmware**    | [MIT License](LICENSE)                                           |
| **Documentation** | [Creative Commons Attribution-ShareAlike 4.0 International (CC-BY-SA-4.0)](https://creativecommons.org/licenses/by-sa/4.0/) |

See the root [LICENSE](LICENSE) file for the combined statement, or the individual `LICENSE` files in `hardware/` and `docs/` for component-specific terms.

---

<p align="center">
  Built by <a href="https://github.com/nickhealthy"><strong>HardCore Electronics</strong></a><br>
  <sub>Designed to move fast, sense everything, and think at the edge.</sub>
</p>
