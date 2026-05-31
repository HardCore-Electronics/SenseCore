# SenseCore V1.0 — Per-Unit Test Log

One row per physical board. Mark each stage `PASS` / `FAIL` / `—` (not yet tested).
Log measured values and anomalies in the Notes column.

---

> ## ✅ RESOLVED 2026-05-31 — supersedes the "host PC USB" hypothesis below
>
> The Stage-2 programming failure on boards #01/#02 is **fixed**. It was NOT a host
> PC / USB controller / driver issue (the 2026-05-22 session's leading hypothesis),
> and NOT a "PC→ESP32 broken" UART fault. **Root cause: auto-reset line polarity.**
> The board wires DTR→Q1→GPIO0 and RTS→Q2→EN, so esptool's default `classic_reset`
> ends with RTS de-asserted → Q2 ON → **EN held LOW**: the chip sits in reset during
> the SYNC loop and never replies ("serial TX path seems to be down"). The PC→chip
> path is fine — a manual SYNC over the inverted reset got a valid ACK, and the board
> flashed and booted. Fix (no respin): inverted `firmware/esptool.cfg`. Verified on
> this same PC (COM11, CP210x v11.5.0.417): flashed 1.19 MB, hash OK; all sensors
> enumerate (IMU 0x47, BME280 0x76, VEML7700 0x10, mic, LED). The 2026-05-22 "lessons
> learned" about not locking in a root cause still stand and were exactly right — the
> answer only became certain when the proposed fix actually flashed the board.
> **Full write-up: `test/doc/Bringup_diagnosis.md`.**

## Boards

| # | Date | Stage 0 Visual | Stage 1 Power | Stage 2 Program | Stage 3 Sensors | Stage 4 Firmware | Stage 5 RF | Stage 6 Battery | Notes |
|---|------|----------------|---------------|-----------------|-----------------|------------------|------------|-----------------|-------|
| 01 | 2026-05-21 | — | PARTIAL | **FAIL** | — | — | — | — | CP2102N enumerates as COM12. Chip alive, ROM 2021-03-27, reset=POWERON, boot=DOWNLOAD(USB/UART0). One-way UART fault: ESP32→PC OK, **PC→ESP32 broken** (CP2102N pin26 → ESP32 GPIO44/U0RXD). |
| 02 | 2026-05-21 | — | PARTIAL | **FAIL** | — | — | — | — | COM14. **Identical failure to board #1**: 117-byte clean boot banner via passive read, same esptool error. Confirms systematic design/layout/library issue — NOT solder. |
| — | 2026-05-22 | n/a | n/a | **FAIL** | n/a | n/a | n/a | n/a | **OneStat_V1** cross-check board (different PCB, different ESP32 part). COM13, CP210x driver **v6.7.0.0** (legacy known-good family, 2014-03-19). `python -m esptool --port COM13 --chip auto chip-id` → "Download mode successfully detected, but getting no sync reply: The serial TX path seems to be down." **Identical symptom to SenseCore #01/#02 despite different board and different driver version.** Refutes earlier CP210x driver hypothesis. |
| 03 | | | | | | | | | |
| 04 | | | | | | | | | |
| 05 | | | | | | | | | |

---

## Measurements template (per board)

Copy/paste for each board you test, fill in the blanks:

```
### Board #__
- Visual: ...
- 3V3 rail (no load): ___ V (target 3.30 ± 0.1 V)
- Idle current @ 5V: ___ mA (target < 50 mA at rest, < 150 mA WiFi TX)
- CP2102N enumeration: COM__ as "CP210x USB to UART Bridge"
- IMU WHO_AM_I (expect 0x47): ___
- I2C scan: addresses found = ___, ___ (expect 0x10, 0x76)
- WS2812B color test: R / G / B / W cycles OK? ___
- WiFi STA RSSI at 2 m from router: ___ dBm (expect > -65 dBm)
- BLE HID pairing: device name = ___
- Charge current @ 5V USB with battery: ___ mA (expect ~500 mA per R5=2kΩ)
- Charge terminate voltage: ___ V (expect ~4.2 V)
- Issues:
  - ...
```

---

## Failure tracking

If a board fails a stage, log here with as much detail as possible — these
become the rework / v1.1 schematic notes.

| Board | Stage | Symptom | Root cause | Fix |
|-------|-------|---------|------------|-----|
| 01, 02 | 2 Program | Both boards: `esptool` reports "Download mode successfully detected, but getting no sync reply: The serial TX path seems to be down." Passive UART read shows identical clean ROM banner (117 bytes) + "waiting for download" → chip TX → PC OK. PC TX → chip RX dead on BOTH boards. Independent OneStat project on the same PC shows the same TX-broken symptom. | **STATUS: ROOT CAUSE NOT YET CONFIRMED — host PC USB OUT path issue.** ~~Earlier hypothesis: CP210x v11.5.0.417 (Win Update 2025-12-10) per [esptool-js#87](https://github.com/espressif/esptool-js/issues/87)~~ — **REFUTED 2026-05-22**: OneStat_V1 on COM13 with driver **v6.7.0.0** (legacy 2014 Silicon Labs known-good family) fails with the *identical* "serial TX path seems to be down" error. Driver version is NOT the discriminator. Confirmed NOT esptool (4.11.0 + 5.2.0 fail), NOT a specific PCB (two unrelated PCBs fail), NOT a specific driver family (v6.x + v11.x both fail), NOT WROOM-1 (OneStat uses a different ESP32 part). Fault is something host-PC-wide affecting USB OUT to all CP210x devices on this Windows machine. | **See "Diagnostic session 2026-05-22" below for what was ruled out and what remains.** |

---

## Lessons learned

- **When two independent projects on the same PC fail identically, suspect host environment FIRST**, regardless of how compelling the hardware-side fault tree looks. Test from a second host (or a Linux live USB on the same PC) before ordering reference boards, inspecting modules for counterfeit markings, or proposing rework. Cost: 10 minutes. Saves: days of red herrings.
- **Loopback "passing" does not prove the USB OUT path is healthy** for protocol traffic. Broken CP210x v11.x dropped esptool sync packets while still passing a passive byte loopback — the failure mode is timing-sensitive, not all-or-nothing.
- **Read `rst:0x1` POWERON between esptool invocations as the auto-reset circuit doing its job**, not as board instability. Misreading reset cause biases the fault tree toward physical/hardware faults.
- **Official esptool troubleshooting is incomplete for this error.** [§"Download mode detected but no sync reply"](https://docs.espressif.com/projects/esptool/en/latest/troubleshooting.html) lists only *"double-check circuit connections on the board"* as the cause — it does **not** mention CP210x driver bugs, host-side USB-UART issues, or bidirectional UART verification. Following the docs verbatim funnels you straight into a PCB/schematic rabbit hole. Treat the official remedy as a subset of causes: **check host driver version first, then board connections.**
- **Don't lock in a root cause from a single corroborating data point.** The CP210x v11.5.0.417 GitHub issue *looked* like the answer because (a) the symptom matched, (b) the version matched, (c) the timing of Windows Update matched. Three matches felt like confirmation. They weren't — the OneStat_V1 cross-check on driver v6.7.0.0 (2026-05-22) showed the same TX-down failure, proving driver version is not the discriminator. **A hypothesis is only confirmed when the proposed fix actually fixes the symptom, OR when a controlled variable swap (different driver, different board, different host) splits the fault.** Until then, write the conclusion as *"working hypothesis, not yet falsified"* — not *"root cause."*
- **Isolation order for "TX path seems to be down" on Windows + CP210x** (when host environment is suspected and driver swap alone doesn't fix): (1) different USB cable, (2) different USB port (direct to motherboard, no hub), (3) disable real-time AV/EDR, (4) Safe Mode + Networking, (5) test on a second host PC. The second host is the definitive split between "this PC" and "everything else."

---

## Diagnostic session 2026-05-22 — what was ruled out

Test platform: OneStat_V1 on COM13 (CP210x v6.7.0.0, instance `C4C09245EB0AF111B56A868C813D7CB7`). Same TX-down failure reproduced as SenseCore #01/#02.

### Ruled out this session

| # | Hypothesis | Test | Result |
|---|---|---|---|
| 1 | esptool baud rate too high (115200 vs cable signal integrity) | `--baud 9600` retry | Error changed to "No serial data received" — but this is *inconclusive*, not a refutation. ESP32-S3 ROM banner prints at fixed 115200, so CP210x at 9600 simply can't decode it. The test does NOT separate host TX integrity from RX baud matching. Lesson: `--baud 9600` is not a useful diagnostic when the chip's boot banner is the host's first signal. |
| 2 | esptool malformed sync packets | `--trace` at 115200 | Trace confirms esptool writes a textbook 46-byte SLIP-framed SYNC every ~150ms. `Write 46 bytes` succeeds (Python `serial.write()` returns success). Chip never replies in ~17 attempts. esptool side is healthy. |
| 3 | Virtual COM / serial filter drivers (com0com, VSPE, Eltima, etc.) interposing | Registry scan: `HKLM:\SYSTEM\CurrentControlSet\Control\Class\{4d36e978...}` UpperFilters/LowerFilters; uninstall list scan; `Win32_SystemDriver` enumeration | **Clean.** No virtual COM software installed. Only filter on the CP210x instance is `silabenm` (Silicon Labs' own enumerator filter — ships with the driver package, not third-party). |
| 4 | Windows Defender real-time scanning of `python.exe` blocking serial I/O | `Add-MpPreference -ExclusionProcess "C:\Python314\python.exe"` (elevated, succeeded; exclusion confirmed) → retry esptool | Same TX-down error. RT scanning of Python is not the cause. Exclusion left in place (harmless). |
| 5 | USB selective suspend powering down the CP210x mid-transfer | Disabled at THREE levels in one elevated batch: (a) `powercfg /setacvalueindex` + `/setdcvalueindex` USB-suspend setting to 0 on both AC/DC, (b) device reg `SelectiveSuspendEnabled=0`, `EnhancedPowerManagementEnabled=0`, (c) device disabled/re-enabled to force re-read | All three confirmed set, device returned Status=OK on COM13. Same TX-down error on retry. Selective suspend is not the cause. |
| 6 | Bad / charge-only USB cable (Espressif's #1 listed cause) | User swapped to a different USB cable | Same TX-down error. Cable is not the cause. |

### Remaining live hypotheses (in priority order for next session)

1. **Specific USB port on this PC** — different port (rear motherboard, no hub) is the cheapest test we haven't run.
2. **Whole-PC USB controller / chipset issue** — would explain identical failures across all 3 boards, both drivers, both cables. Splits with: second host PC.
3. **Windows USB stack regression** — would also explain everything. Splits with: Linux live USB on the same PC (same hardware, different OS).
4. **Fresh CP210x driver reinstall** from Silicon Labs (clean stack, last software hail-mary).
5. **Defender network protection / Attack Surface Reduction rules** — low probability for serial I/O, but cheap to check if elevated session is available.

### Striking pattern observed this session

The fault is **asymmetric**: chip → host direction works (boot banner consistently received → that's how esptool detects "Download mode successfully" before sync), but host → chip direction is broken (sync packets vanish). Across 3 PCBs, 3 CP210x chips, 2 driver versions, and 2 cables, the **only invariant is the host PC** (and specifically its USB controller / port / OS). That's where to look next session.

### Resume tomorrow with

```
python -m esptool --port COM13 --baud 115200 --chip auto chip-id
```

If using a different USB port: re-check COM port assignment first with `Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match 'CP210x' }`.
