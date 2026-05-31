# Worknote: SenseCore V1.0 Schematic & PCB

**Date: 2026-03-21 | Ref: SenseCore_Design_Review_V1.0.md**
**Status: COMPLETE (2026-04-04) — schematic & PCB verified, 55 components, ready for fab**

---

## 1. Summary of Changes from v1.0

v1.1 is a significant rework driven by application-focused design review.
See `SenseCore_Design_Review_v1.1.md` for full rationale.

| Change | v1.0 | v1.1 |
|--------|------|------|
| Board size | 60x26mm | **48×28mm** |
| Row spacing | 20.32mm (0.8") | N/A (no 2x16 headers) |
| Headers | 2x16 THT (H1, H2) | **1x4 UART header (J4)** |
| Expansion | Headers + Qwiic | **Qwiic (J3) + 1x4 UART (J4)** |
| USB bridge | None (native USB only) | **CP2102N-A02-GQFN28R (C964632) + auto-reset** |
| Buttons | USER(SW1)+BOOT(SW2)+RESET(SW3) | **USER(SW1)+RESET(SW2) — BOOT removed** |
| USB-C | C2765186 (SMD) | Keep (same) |
| Sensors | IMU + mic + BME280 + VEML7700 | Keep all (same) |
| Battery | J2 + MCP73831 | Keep (same) |
| Mounting | None | **Add 4x M2 holes** |

---

## 2. Schematic Changes — Step by Step

### Phase 1: Remove components — DONE
- [x] H1, H2 (2x16 headers) deleted with all wires
- [x] BOOT button removed; SW2 reused as RESET button (SW1=User, SW2=Reset)
- [x] Orphaned nets cleaned up

### Phase 2: Add CP2102N USB-UART bridge — DONE
- [x] CP2102N-A02-GQFN28R placed (LCSC **C964632**, not C6568)
- [x] Wired: VDD→3V3(pin6), VREGIN→VBUS(pin7), VBUS→VBUS(pin8), D+→USB_DP(pin4),
  D-→USB_DM(pin5), TXD→UART_RX(pin26), RXD→UART_TX(pin25), DTR→CP_DTR(pin28),
  RTS→CP_RTS(pin24), GND(pin3,pin29/EP)
- [x] Bypass caps added: C16(100nF on VDD), C17(4.7uF on VREGIN), C18(100nF on VBUS)

### Phase 3: Add auto-reset circuit — DONE
- [x] Q1, Q2: SS8050 NPN SOT-23 (LCSC **C22458785**)
- [x] R12(10kΩ): CP_DTR → R12 → Q1 base; Q1 collector → BOOT; Q1 emitter → GND
- [x] R13(10kΩ): CP_RTS → R13 → Q2 base; Q2 collector → RESET; Q2 emitter → GND
- [x] C19(100nF): CP_DTR → RESET (EN)
- [x] C20(100nF): CP_RTS → BOOT (GPIO0)
- [x] R9(10kΩ): RESET → 3V3 pull-up (pre-existing)
- [x] R14(10kΩ): BOOT → 3V3 pull-up
- [x] C10(100nF): RESET → GND filter (pre-existing)

### Phase 4: Add 1x4 UART header (J4) — DONE
- [x] J4: PZ2.54-1x4-11.2 (LCSC **C29779969**), THT
- [x] Pin 1=UART_TX, Pin 2=UART_RX, Pin 3=3V3, Pin 4=GND

### Phase 5: USB signal routing — DONE (Option A)
- [x] **Option A implemented**: CP2102N owns USB D+/D- via U5 ESD
- [x] ESP32-S3 native USB (GPIO19/20) freed — NC in schematic
- [x] Signal path: J1 → USB_DP_J/USB_DM_J → U5 (ESD) → USB_DP/USB_DM → U9 (CP2102N)

### Phase 6: Cleanup and verify — DONE
- [x] Netlist verified: 55 components, 40 nets, 0 single-pin nets
- [x] All GPIO assignments match CLAUDE.md
- [x] Qwiic nets labeled: QWIIC_SDA, QWIIC_SCL (via R3/R4 from I2C_SDA/SCL)
- [x] Schematic saved

---

## 3. New Component List (additions)

| Ref | Part | LCSC | Package | Purpose |
|-----|------|------|---------|---------|
| U9 | CP2102N-A02-GQFN28R | C964632 | QFN-28 | USB-UART bridge |
| Q1 | SS8050 | C22458785 | SOT-23 | Auto-reset NPN (DTR→GPIO0) |
| Q2 | SS8050 | C22458785 | SOT-23 | Auto-reset NPN (RTS→EN) |
| C16 | 100nF 0402 | C1525 | 0402 | CP2102N VDD bypass |
| C17 | 4.7uF 0402 | C23733 | 0402 | CP2102N VREGIN bypass |
| C18 | 100nF 0402 | C1525 | 0402 | CP2102N VBUS bypass |
| C19 | 100nF 0402 | C1525 | 0402 | Auto-reset DTR→EN cap |
| C20 | 100nF 0402 | C1525 | 0402 | Auto-reset RTS→GPIO0 cap |
| R12 | 10kΩ 0402 | C25744 | 0402 | Q1 base current limiter |
| R13 | 10kΩ 0402 | C25744 | 0402 | Q2 base current limiter |
| R14 | 10kΩ 0402 | C25744 | 0402 | GPIO0/BOOT pull-up to 3V3 |
| J4 | PZ2.54-1x4-11.2 | C29779969 | THT | UART output header |

**Total new: 12 components**

## 4. Removed Component List

| Ref | Part | Reason |
|-----|------|--------|
| H1 | 1x16 THT header | Replaced by Qwiic + 1x4 UART |
| H2 | 1x16 THT header | Replaced by Qwiic + 1x4 UART |
| (BOOT btn) | Tactile switch | Auto-reset handles boot mode; SW2 reused as RESET |

**Total removed: 3 components** (H1, H2, BOOT button)

**Net component count: 46 - 3 + 12 = 55 components**

### Actual additions (executed 2026-04-04)
| Ref | Part | LCSC | Purpose |
|-----|------|------|---------|
| U9 | CP2102N-A02-GQFN28R | C964632 | USB-UART bridge (replaced CP2102-GMR) |
| C16 | 100nF 0402 | C1525 | CP2102N VDD bypass |
| C17 | 4.7uF 0402 | C23733 | CP2102N VREGIN bypass |
| C18 | 100nF 0402 | C1525 | CP2102N VBUS bypass |
| R12 | 10kΩ 0402 | C25744 | Auto-reset Q1 base resistor (DTR) |
| R13 | 10kΩ 0402 | C25744 | Auto-reset Q2 base resistor (RTS) |

---

## 5. PCB Impact

### Board size reduction
- v1.0 headers: 2x 40.64mm = major size constraint
- v1.1: Qwiic (6mm) + 1x4 header (10.2mm) = much smaller
- Final board size: **48×28mm** (vs 60×26mm)
- PCB cost reduction (~14% less board area)

### PCB Layout — COMPLETE (2026-04-04)
- [x] Board outline: 48×28mm
- [x] 2× M1.5 mounting holes (1.6mm drill / 2.4mm pad), left corners
- [x] Auto-routed: 795 tracks (Top: 360, Inner2: 108, Bottom: 327), 100 vias
- [x] Copper pours: GND on Top/Inner1/Bottom, 3V3+VBUS split on Inner2
- [x] DRC: 0 errors
- [x] Design rules: Custom Config (JLCPCB Multi-Layer based), 0.2mm default track, 0.25mm/0.45mm via

---

## 6. Critical Design Decision (Phase 5) — RESOLVED

**Option A implemented**: CP2102N owns USB D+/D-. ESP32-S3 native USB (GPIO19/20) freed.
USB data path: J1 → U5 (ESD) → U9 (CP2102N) → UART → U1 (ESP32-S3).
Programming and data transfer via UART (up to 921600 baud).

---

## 7. API Notes (from v1.0 experience)

- `sch_create_net_flag` and `sch_create_net_port` TIMEOUT — use `sch_create_wire` with `net` param
- Pin coordinates use negative Y — same for wire creation
- New components MUST have `uniqueId` assigned to appear in netlist
- Must `sch_save` to refresh netlist after adding components
- Max 3 parallel MCP requests — WebSocket drops otherwise
- Wire creation fails at exact pin coordinates — use 1-2px offset

---

---

## 8. Schematic Review Summary (2026-04-04)

All issues found during review have been resolved. Final verified state:

**55 components | 40 nets | 0 single-pin nets | 0 errors**

### Changes made during review session:
1. **U9 swapped**: CP2102-GMR (C6568) → CP2102N-A02-GQFN28R (C964632)
2. **C16/C17/C18 added**: CP2102N bypass caps (100nF VDD, 4.7uF VREGIN, 100nF VBUS)
3. **R12/R13 added**: 10kΩ base current limiters for Q1/Q2 auto-reset transistors
4. **SW2 clarified**: Kept as reset button (SW1=User, SW2=Reset), docs updated
5. **J3 Qwiic nets labeled**: QWIIC_SDA/QWIIC_SCL (distinct from I2C_SDA/SCL via R3/R4)

### Confirmed correct (no action needed):
- D1 (WS2812B) DOUT pin NC — single LED, no cascade
- J1 SBU1/SBU2 pins NC — unused in USB 2.0
- U4 (AP2112K) EN tied to VIN — always enabled
- USB VBUS path: J1 → VB → L1 ferrite → VBUS — correct EMI filtering
- All sensor wiring (U2/U6/U7/U8) verified against design spec
- Auto-reset circuit matches Espressif DevKitC-1 reference
  > **[CORRECTION 2026-05-31 — this claim is WRONG.]** Verified against the live
  > schematic netlist AND the DevKitC-1 V1.1 schematic (hardware/datasheet/
  > SCH_ESP32-S3-DevKitC-1_V1.1_20220413.pdf, p.2). SenseCore does NOT match the
  > DevKitC. DevKitC maps **DTR→Q1→EN, RTS→Q2→GPIO0** with no coupling caps.
  > SenseCore maps **DTR→Q1→GPIO0, RTS→Q2→EN** (swapped) and adds coupling caps
  > C19/C20. Consequence (BENCH-VERIFIED 2026-05-31 on COM11): esptool's default
  > `classic_reset` ends with RTS de-asserted → Q2 ON → EN held LOW, so the chip is
  > stuck in reset during the SYNC loop → flash fails with "Download mode detected,
  > no sync reply". (The chip does briefly reach download — a coupling-cap pulse —
  > but EN drops low again.) This is the bring-up failure; board hardware is good.
  > Fix (no respin, verified to connect): inverted `firmware/esptool.cfg`. See
  > test/doc/Bringup_diagnosis.md, Finding 1.

### Note for PCB layout:
- R3/R4 (4.7kΩ) are in series between I2C bus and Qwiic — not pull-ups to 3V3.
  No external I2C pull-ups in design; relies on ESP32-S3 internal pull-ups (~45kΩ).
  Monitor signal quality in prototype testing with external Qwiic devices.

*Schematic v1.1 verified and locked. Ready for PCB layout.*

---

## 9. Pre-Fab Validation Review (2026-04-17)

**Trigger:** U6 and U9 replaced due to LCSC stock shortage. Full schematic re-validation performed before JLCPCB fab order — every pin-to-net connection checked against datasheets and ESP32-S3-DevKitC-1 V1.1 reference design via EasyEDA MCP.

### Parts Replaced
| Ref | Old Part (LCSC) | New Part (LCSC) | Status |
|-----|----------------|-----------------|--------|
| U9 | CP2102N-A02-GQFN28 (C1550553) | CP2102N-A02-GQFN28R (C964632) | ✓ Drop-in, same pinout |
| U6 | MSM261D3526Z1CM (C966937) | MSM261DGT003 (C48227730) | ✓ Drop-in, same footprint, VDD 1.6–3.6V, SNR 64dB (was 62dB) |

### CRITICAL BUGS FOUND

**1. U2 (ICM-42688-P) Pin 5 VDDIO — NOT CONNECTED TO POWER**

VDDIO (Pin 5) is on net `IMU_REGOUT` with only C12 (1µF) to GND — no supply connection. Net name is a carry-over error from MPU-6050 reference (which had a REGOUT pin). ICM-42688-P Pin 5 is VDDIO (input, 1.71–3.6V). Without power, SPI interface is dead.

→ **Fix required:** Wire Pin 5 to 3V3.

**2. U2 (ICM-42688-P) — Missing 2.2µF bypass cap on VDD**

Datasheet Table 11 requires C2 = 2.2µF X7R on VDD (Pin 8) for charge pump stability. No 2.2µF cap exists in the design. Shared 3V3 rail caps (100nF, 1µF, 10µF) are not a substitute — the 2.2µF must be close to the IC.

→ **Fix required:** Add 2.2µF 0402 X7R cap on VDD (Pin 8) to GND, placed adjacent to U2.

### All Other Circuits Verified OK
- Auto-reset circuit: cross-coupled topology correct (DTR→R12→Q1→BOOT, RTS→R13→Q2→RESET, C19: DTR→RESET, C20: RTS→BOOT)
  > **[CORRECTION 2026-05-31.]** The *netlist* above is accurately transcribed,
  > but calling it "cross-coupled" / DevKitC-correct is wrong. DTR→Q1→BOOT and
  > RTS→Q2→RESET is the SWAP of the DevKitC mapping (DTR→EN, RTS→GPIO0). Because of
  > that swap, esptool's default reset ends with EN held LOW (RTS de-asserted →
  > Q2 ON), so the chip is stuck in reset during SYNC → no reply (bench-verified
  > 2026-05-31; hardware is good). Fix: inverted firmware/esptool.cfg (no respin,
  > verified to connect).
  > Detail: test/doc/Bringup_diagnosis.md, Finding 1. For any V1.1/V2, rewire to
  > the true DevKitC topology (DTR→Q1→EN, RTS→Q2→GPIO0, drop C19/C20) so
  > esptool's default works with no config file.
- CP2102N UART crossing: Pin25(RXD)→UART_TX←ESP32 TXD0, Pin26(TXD)→UART_RX←ESP32 RXD0 ✓
- BAT54C power OR: A1→VBAT, A2→VBUS, K→VIN ✓
- AP2112K, MCP73831, BME280, VEML7700, MSM261DGT003, USB-C/ESD, strapping pins, I2C, WS2812B, J4 — all verified ✓

### Advisory
- Charging LED (D2): verify STAT open-drain circuit has pull-up for LED operation
- I2C: no external pull-ups, internal only (~45kΩ) — monitor Qwiic signal quality

### Fixes Applied (2026-04-17)
1. **U2 Pin 5 VDDIO → 3V3**: Changed `IMU_REGOUT` net to `3V3` on both wires (e8005, e7479). C12 (1µF) now bypasses VDDIO to GND correctly.
2. **C21 (2.2µF) added**: CL05A225MQ5NSNC (LCSC C12530), 0402 X5R, placed adjacent to U2, wired 3V3→GND. Designator C21, uniqueId gge57.
3. **Charging LED (D2) rewired**: R8 Pin 1 changed from CHG_STAT to VBUS; D2 cathode changed from GND to CHG_STAT. Circuit now: VBUS→R8(1kΩ)→D2(A→K)→STAT. LED lights during charging per MCP73831 datasheet.

Schematic exported: `hardware/schematic/SCH_SenseCore_V1_2026-04-17.pdf`

**Status: ALL FIXES COMPLETE — ready for PCB layout update and fab order.**
**Component count: 56** (was 55, +1 C21)
