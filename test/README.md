
# SenseCore V1.0 — PCB Bring-up & Test Plan

**Board: SenseCore V1.0** (48×28mm, 4-layer, 56 components)
**Schematic rev: 2026-04-17** (post-fix: U2 VDDIO→3V3, C21 added, D2 rewired)
**Test start date: 2026-05-21**

This folder tracks the prototype bring-up of the first physical SenseCore boards
returned from JLCPCB. Tests are staged — each stage gates the next, so we don't
power damaged hardware or chase nonsense bugs.

---

## Stage Overview (gate each before next)

| # | Stage | Tool/Setup | Pass criterion | Doc |
|---|-------|------------|----------------|-----|
| 0 | Visual inspection (no power) | Loupe, multimeter | No shorts, no missing parts, no tombstones | `01_visual_inspection.md` |
| 1 | Power bring-up (current-limited) | Bench PSU, multimeter | VBUS=5V, 3V3=3.3V, <50mA idle, no smoke | `02_power_bringup.md` |
| 2 | Programming & auto-reset | USB-C, esptool | CP2102N enumerates, flash + reset works without holding buttons | `03_programming.md` |
| 3 | Sensor bring-up (per IC) | Test sketches | WHO_AM_I / ID readbacks, I2C scan finds 0x10 + 0x76 | `04_sensors.md` |
| 4 | Full firmware boot | Production firmware | All 3 modes load, web dashboard reachable | `05_full_firmware.md` |
| 5 | Functional & RF tests | WiFi router, BLE host | WiFi connects, BLE HID pairs, antenna OK at 2m+ | `06_functional.md` |
| 6 | Battery & charging | LiPo cell, USB | Charge LED on, charge terminates ~4.2V, runs on bat | `07_power_battery.md` |

---

## Per-unit log

Each board gets a row in `test_log.md`. Track:
- Board serial (Sharpie on PCB, e.g. `#01`, `#02`)
- Pass/fail per stage
- Anomalies / measurements (3V3 actual, idle current, etc.)

Don't move a board to the next stage until current one passes.

---

## Watch-out list (known risks from design review)

These are the spots where v1.0 is most likely to misbehave — check first if a stage fails:

1. **U2 ICM-42688-P VDDIO** — schematic was fixed late. Verify Pin 5 actually has 3.3V on PCB before blaming SPI bugs.
2. **C21 (2.2µF on U2 VDD)** — added late, confirm it's populated and oriented correctly.
3. **D2 charging LED** — circuit was rewired; verify LED lights when USB connected with a battery on J2.
4. **CP2102N auto-reset** — this WAS the boards #01/#02 Stage-2 failure. **RESOLVED 2026-05-31 (see `test_log.md` and `doc/Bringup_diagnosis.md`).**
   - **Root cause = reset line polarity, not the driver and not the host.** The board wires DTR→Q1→GPIO0, RTS→Q2→EN, so esptool's default `classic_reset` leaves EN held LOW at the end → chip stuck in reset → "serial TX path seems to be down." Fix: the inverted `firmware/esptool.cfg` (already in the repo); run esptool/PlatformIO from `firmware/` so it's auto-loaded.
   - ~~Downgrade the CP210x driver to v6.7.x~~ — **DISPROVEN.** The v11.x driver hypothesis (esptool-js#87) was refuted on 2026-05-22 (OneStat failed identically on v6.7.0.0) and again on 2026-05-31, when the board flashed cleanly on **v11.5.0.417** once `esptool.cfg` was used. Do NOT chase the driver version.
   - If flashing still fails: confirm you're running from `firmware/` (esptool prints "Loaded custom configuration from ...esptool.cfg"), then read the boot mode with `python test/raw_listen.py COMxx`.
5. **I2C pull-ups** — none external; relies on ESP32-S3 internal ~45kΩ. Long Qwiic cables may fail.
6. **Antenna keepout** — 15mm beyond module; check no copper crept in on any layer (visual under loupe near module end).
7. **Mic sound hole** — Ø1.0mm NPTH, no copper within 0.5mm. Verify hole is open (not flooded with solder mask or flux).
8. **VEML7700 optical window** — solder mask should be open over photodiode. If sensor reads zero lux in daylight, suspect window blocked.
9. **BME280 thermal coupling** — should be ≥10mm from U1. Temperature reading offset of >2°C from ambient indicates MCU heat leaking in.
10. **M1.5 mounting holes** — verify 1.6mm drill diameter accepts an M1.5 screw cleanly.

---

## Required equipment

- USB-C cable (data, not charge-only)
- Bench PSU with current limit (set to 200mA for first power-up)
- Multimeter (DMM)
- Logic analyzer or scope (Saleae / DS1054Z) — for SPI/PDM/UART debug if needed
- LiPo battery (502030 or 602035, JST-SH 2P, **verify polarity** before plugging)
- Phone/laptop with WiFi for dashboard test
- Phone with BLE HID (any Bluetooth keyboard host) for HID test

## Firmware build environment

- ESP-IDF v5.x (already set up — see `firmware/main/`)
- Build: `idf.py build`
- Flash: `idf.py -p COMx flash monitor` (Windows; COM port from Device Manager)

---

*Test plan derived from `hardware/doc/SenseCore_Design_Review_V1.0.md` and `worknote_sch_V1.0.md`.*
