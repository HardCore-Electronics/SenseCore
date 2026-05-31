# SenseCore V1.0 Design Review — Demand → Function → Implementation

**Date: 2026-03-21 | Revised: 2026-04-04 | Status: COMPLETE — schematic & PCB done, ready for fab**

**Note**: V1.0 is the first physical board. Internal revision history (sensor addition,
CP2102N rework) is tracked in `worknote_sch_V1.0.md`. Future board revisions: V1.1, V1.2, etc.

---

## 1. Application Scenarios (WHO does WHAT?)

### Scenario A: Human Activity Recognition (HAR) — PRIMARY
- **User**: Fitness coach, physiotherapist, sports researcher
- **Activity**: Attach to body/equipment → record motion → classify exercises/gestures
- **Examples**: Gym training rep counting, patient rehabilitation gesture tracking, sports form analysis
- **Power**: **Battery-powered** (untethered on body)
- **Mounting**: Wrist strap, belt clip, equipment mount
- **Duration**: 1–8 hours per session
- **Needs**: Small, lightweight, battery, mounting solution, wireless or logged data

### Scenario B: Robot/Drone Control & Sensing — PRIMARY
- **User**: Robotics hobbyist, drone developer, automation engineer
- **Activity**: Mount on robot/drone → provide attitude/position data → or use as gesture controller
- **Examples**: Drone attitude estimation, robot arm position feedback, vibration monitoring, hand gesture controller
- **Power**: **Battery-powered** or powered by robot/drone's own supply
- **Mounting**: Screw mount, bracket, adhesive
- **Duration**: Minutes to hours
- **Needs**: Lightweight, mountable, real-time data output (UART/I2C to host MCU), low latency

### Scenario E: Vibration Monitoring / Predictive Maintenance — PRIMARY
- **User**: Maintenance technician, facility manager, workshop owner, HVAC contractor
- **Activity**: Mount on motor/pump/fan/compressor → learn normal vibration → detect anomalies → MQTT alert
- **Examples**: CNC spindle health, HVAC compressor monitoring, pump bearing wear detection, 3D printer axis diagnostics
- **Power**: **USB-powered** (permanent installation) or **battery** (temporary diagnostics)
- **Mounting**: Bolt-on via M2 holes or magnetic mount, rigid coupling to machine housing near bearing/shaft
- **Duration**: Continuous (days–months for permanent), hours for diagnostic sessions
- **Needs**: High-frequency IMU sampling (4kHz+), FIFO buffering, temperature context (BME280), WiFi/MQTT connectivity, on-device anomaly detection, rigid mechanical mounting
- **Key hardware requirements**:
  - ICM-42688-P at 4kHz ODR (Nyquist covers faults up to 2kHz: unbalance, misalignment, bearing wear)
  - BME280 temperature correlation — vibration signatures shift with thermal state, reducing false alarms
  - M2 mounting holes for rigid bolt-on attachment (vibration measurement requires mechanical coupling)
  - Solid GND plane under IMU — critical for noise floor at high sample rates

### Scenario C: TinyML Development at Desk — SECONDARY
- **User**: ML engineer / embedded developer
- **Activity**: Collect IMU data → train model in Edge Impulse → deploy back to board
- **Connection**: USB to laptop (tethered during development)
- **Power**: USB-powered
- **Needs**: USB data streaming, reliable programming, serial monitor

### Scenario D: Classroom / Workshop Demo — SECONDARY
- **User**: Instructor / student
- **Activity**: Run pre-built gesture recognition demo, show real-time inference
- **Connection**: USB to projector laptop
- **Needs**: Instant demo mode, visible LED feedback, simple button interaction

### Key Insight
**Scenarios A, B, and E are the deployment targets.** Scenarios C and D are the development path TO those targets. The product must work great in all five, but physical design (size, mounting, battery) should optimize for A, B, and E.

**Scenario E (Vibration Monitoring) is the strongest commercial application** — clear industrial pain point, quantifiable ROI (prevented downtime), and SenseCore's sensor suite (IMU + temperature + WiFi) is a natural fit. It also validates the "same hardware, different product positioning" strategy: the Vibration Monitoring Kit is the same SenseCore board with vibration-focused firmware, docs, and mounting accessories.

---

## 2. Functional Requirements

### 2.1 Must-Have (Core Value)
| Function | Why | Component |
|----------|-----|-----------|
| ESP32-S3 MCU | TinyML inference engine | U1 (WROOM-1) |
| 6-axis IMU | Primary sensor for motion AI | U2 (ICM-42688-P) |
| USB-C connection | Programming + data transfer | J1 (SMD, C2765186) |
| USB-UART bridge | Reliable programming, driverless | **CP2102N (add)** |
| Auto-reset circuit | Seamless flash/reset via USB | **2x SS8050 + passives (add)** |
| User button | Mode selection, interaction | SW1 |
| Reset button | Emergency recovery | SW2 (keep) |
| Status LED | Visual feedback (inference result) | D1 (WS2812B) |
| LiPo battery + charger | Untethered deployment (HAR/robot) | J2, U3 (MCP73831) |
| OR-ing diode | USB/battery power switching | D3 (BAT54C) |
| 3.3V regulation | Power management | U4 (AP2112K) |
| ESD protection | USB data line protection | U5 (USBLC6) |

### 2.2 Differentiation Sensors (Keep All for v1.0)
| Sensor | BOM Cost | Use Case | Decision |
|--------|----------|----------|----------|
| ICM-42688-P (IMU) | ~$2.50 | Core — gesture, activity, vibration (4kHz+, FIFO, ±16g) | **KEEP** |
| MSM261DGT003 (mic) | ~$0.50 | Sound classification, machine fault audio signature | **KEEP** |
| BME280 (env) | ~$1.80 | Altitude (drone), vibration temp context, environmental | **KEEP** |
| VEML7700 (light) | ~$0.60 | Indoor/outdoor, day/night detection | **KEEP** |

Evaluate after v1.0 launch based on user feedback. All four together make SenseCore a **sensor fusion** platform, not just an IMU board. For vibration monitoring specifically, the IMU + BME280 combination enables **temperature-aware anomaly detection** — the model learns that vibration signatures shift with thermal state, dramatically reducing false alarms compared to threshold-only approaches.

### 2.3 Expansion
| Function | Component | Decision |
|----------|-----------|----------|
| Qwiic/STEMMA QT | J3 (JST-SH 4-pin) | **KEEP** — plug-and-play I2C expansion |
| I2C series resistors | R3, R4 (4.7kΩ) | **KEEP** — between internal I2C bus (I2C_SDA/SCL) and Qwiic (QWIIC_SDA/SCL) |

---

## 3. Design Decisions (with analysis)

### D1: USB-UART Bridge — ADD CP2102N

**Decision: Add CP2102N** with auto-reset circuit.

| Criterion | CP2102N | CH340C |
|-----------|---------|--------|
| Unit cost | $1.50 | $0.35 |
| Driver | **Driverless** (Win10+, macOS, Linux) | Needs driver install |
| Package | QFN-28 | SOP-16 (easier hand-solder) |
| Espressif ref | ESP32-S3-DevKitC-1 uses this | Used on cheaper variants |

At $34.99–39.99 retail, $1.50 is easily absorbed. Driverless experience aligns with "AI pipeline documentation IS the product" — zero friction from plug-in to first flash.

**Auto-reset circuit (from Espressif DevKitC-1 reference):**
> **[CORRECTION 2026-05-31 — NOT the DevKitC reference; mislabeled.]** The circuit
> drawn below is what was actually built, but it does NOT match DevKitC-1 and does
> NOT work with esptool's default reset. The real DevKitC-1 maps **DTR→Q1→EN,
> RTS→Q2→GPIO0** with NO coupling caps. The circuit below swaps that (DTR→GPIO0,
> RTS→EN) and adds the 100nF couplers. Because of that swap, esptool's default reset
> ends with EN held LOW (RTS de-asserted → Q2 ON), so the chip sits in reset during
> the SYNC loop and never replies → V1 flash bring-up fails ("no sync reply").
> Bench-verified 2026-05-31: hardware is good; esptool CONNECTS with the inverted
> `firmware/esptool.cfg`. Fix (no respin). See test/doc/Bringup_diagnosis.md, Finding 1.
```
CP2102N                                         ESP32-S3
  DTR ──┬──[100nF]─────────────────────────────→ EN
        └──[10kΩ]──→ Base Q1 (SS8050)
                      Emitter → GND
                      Collector ──────────────→ GPIO0

  RTS ──┬──[100nF]─────────────────────────────→ GPIO0
        └──[10kΩ]──→ Base Q2 (SS8050)
                      Emitter → GND
                      Collector ──────────────→ EN

  EN: 10kΩ pull-up to 3V3 (R9) + 100nF filter cap to GND (C10)
  GPIO0: 10kΩ pull-up to 3V3 (R14)
```
> NOTE: the ASCII above is itself self-contradictory vs DevKitC even as drawn — it
> shows DTR's 100nF going to EN but DTR's transistor collector going to GPIO0. That
> is the swapped mapping described in the correction, confirmed by the live netlist.

**Components added (confirmed in schematic 2026-04-04):**
- U9: CP2102N-A02-GQFN28R (LCSC **C964632**) — $1.50
- Q1, Q2: 2x SS8050 NPN SOT-23 (LCSC C22458785) — $0.02
- C19, C20: 2x 100nF 0402 (auto-reset caps) — $0.02
- R12, R13: 2x 10kΩ 0402 (base current limiters) — $0.02
- R14: 10kΩ 0402 (GPIO0/BOOT pull-up) — $0.01
- C16: 100nF 0402 (U9 VDD bypass) — $0.01
- C17: 4.7uF 0402 (U9 VREGIN bypass) — $0.02
- C18: 100nF 0402 (U9 VBUS bypass) — $0.01
- J4: 1x4 pin header 2.54mm THT (LCSC C29779969) — $0.10
- Total: ~$1.71 (12 components added)

**Components REMOVED:**
- H1, H2 (2x16 THT headers) — replaced by Qwiic + 1x4 UART
- BOOT button — auto-reset handles boot mode; SW2 reused as reset button

### D2: Battery — KEEP LiPo (Button Cells NOT Viable)

**Decision: Keep LiPo battery circuit.** Primary scenarios (HAR, robot/drone) require untethered operation. Vibration monitoring uses USB power for permanent installations but battery for temporary diagnostic sessions.

**Why not button cells (CR2032)?**
ESP32-S3 draws 80–100mA continuous in active mode. CR2032 max continuous output is only
15–25mA — the cell would brown-out instantly. Even 2x CR2032 in series (6V) can't deliver
the required current. This is a fundamental physics limitation, not a design choice.

| Battery Type | Voltage | Capacity | Max Continuous | ESP32-S3 Runtime | Viable? |
|---|---|---|---|---|---|
| CR2032 | 3.0V | 220mAh | 15–25mA | **brown-out** | **NO** |
| 2x CR2032 series | 6.0V | 220mAh | 15–25mA | **brown-out** | **NO** |
| LIR2450 (rechargeable coin) | 3.6V | 120mAh | ~100mA | 1.5 hours | Marginal |
| **LiPo 502030** | **3.7V** | **250mAh** | **500mA+** | **3.1 hours** | **YES** |
| **LiPo 602035** | **3.7V** | **350mAh** | **500mA+** | **4.4 hours** | **YES** |

**Battery mounting strategy:**
| Level | Solution | For Who |
|-------|----------|---------|
| **PCB** | JST-SH connector (J2, SM02B-SRSS) + MCP73831 charger + charge LED | All users |
| **Accessory** | Reference LiPo: **502030** (5×20×30mm, ~250mAh) or **602035** (6×20×35mm, ~350mAh) | Sold separately |
| **3D case** | Battery compartment underneath PCB, JST wire routes internally | Users who buy case |

**Runtime estimates:**
| Mode | Current | With 250mAh | With 350mAh |
|------|---------|-------------|-------------|
| Active (Wi-Fi off, IMU streaming) | ~80mA | 3.1 hours | 4.4 hours |
| Light sleep (periodic wake) | ~5mA | 50 hours | 70 hours |
| Deep sleep (wake on interrupt) | ~10µA | 2.9 years | 4.0 years |

### D3: Headers — REDUCE to Qwiic + 1x4 UART Mini-Header

**Decision: Replace 2x16 headers with Qwiic (existing J3) + 1x4 UART header.**

Current 2x16 (32 pins) is overengineered for HAR/robotics deployment. Users don't
breadboard when the board is strapped to a wrist or mounted on a drone.

**Why not Qwiic-only?**
Qwiic provides I2C (SDA/SCL/3V3/GND) which covers sensor expansion. But both primary
scenarios need **UART** — the standard way to send inference results to a robot/drone
host MCU. UART is not available through Qwiic.

**Connector strategy:**
```
J3: Qwiic (JST-SH 4-pin, 1mm pitch) — I2C sensor expansion
    GND, 3V3, SDA, SCL
    Already in design, proven ecosystem

J4: UART mini-header (1x4 THT, 2.54mm pitch) — robot/host integration
    Pin 1: TX   — UART transmit (inference results out)
    Pin 2: RX   — UART receive (commands in)
    Pin 3: 3V3  — Power reference
    Pin 4: GND  — Ground
```

**Comparison of options:**
| Option | Footprint | I2C | UART | GPIO | Board Size Impact |
|--------|-----------|-----|------|------|-------------------|
| 2x16 headers (current) | 2× 40.6mm edge | Yes | Yes | 17 pins | 60×26mm required |
| 1x8 header | 20.3mm edge | Yes | Yes | 1 pin | ~45×22mm possible |
| **Qwiic + 1x4 header** | **10.2mm edge** | **Yes (Qwiic)** | **Yes (1x4)** | **No** | **48×28mm possible** |
| Qwiic only | 0mm edge | Yes | **No** | **No** | Smallest, but too limiting |

**Value-add accessory: "SenseCore DevKit Breakout Board"**

For developers who need full GPIO access during prototyping, offer a separate breakout:

```
SenseCore                    DevKit Breakout Board ($9.99)
  [Qwiic] ──cable──→ [Qwiic in] → I2C broken out to headers
  [1x4 UART] ─cable→ [UART in]  → UART + extra headers
                                 → Grove connectors
                                 → Breadboard-friendly 2.54mm pitch
                                 → Screw terminals for field wiring
```

This lets:
- **Deployers** (HAR/robot): use SenseCore alone — minimal, lightweight
- **Developers** (desk): plug into breakout for full breadboard access
- **Revenue**: additional SKU at $9.99

**Impact on board size:**
- Remove 2x 40.6mm headers → save ~70mm of board edge
- Add 1x4 header (10.2mm) at one edge
- Board could shrink to **48×28mm** — dramatically better for wearable/robot
- Or **~45×22mm** with comfortable component spacing

### D4: Buttons — REMOVE BOOT, KEEP RESET + USER

**Decision:**
- **REMOVE old BOOT button** — auto-reset circuit handles boot mode via CP2102N DTR/RTS
- **KEEP SW2 (RESET)** — emergency recovery from bricked firmware ($0.02, safety net)
- **KEEP SW1 (USER)** — mode selection, interaction during deployment
- Designators: SW1 = User, SW2 = Reset (sequential numbering, no gaps)

### D5: Sensors — KEEP ALL

See Section 2.2. All four sensors stay for v1.0 launch. Evaluate based on market feedback.

### D6: 3D-Printed Enclosure — DESIGN AS ACCESSORY

**Modular case system:**

**Base case (universal):**
- Holds PCB + LiPo battery (battery underneath PCB)
- Exposes: USB-C port, user button, reset button (recessed), LED window, mic hole, BME280 vent, light sensor window
- Internal JST wire routing for battery

**Snap-on mount adapters (application-specific):**
| Adapter | For Scenario | Attachment |
|---------|-------------|------------|
| **Wrist strap** | HAR (gym, rehab) | Watch-style band clips onto case |
| **Belt/equipment clip** | HAR (sports) | Spring clip |
| **Drone mount plate** | Robot/drone | M3 screw holes + vibration damping |
| **Machine bolt mount** | Vibration monitoring | Direct bolt-on bracket for motor/pump housing, rigid coupling |
| **Magnetic mount** | Vibration diagnostics | Magnetic base for temporary placement on steel machinery |
| **Tripod adapter** | Lab/classroom | 1/4"-20 thread |

**PCB requirements for case:**
- **2× M1.5 mounting holes** at left-side corners (1.6mm drill / 2.4mm pad)
- All connectors (USB-C, Qwiic, battery) at board edges
- Consistent component height profile for case fit

---

## 4. Updated Signal Flow

```
                                   ┌────────────────────────────────┐
                                   │    ESP32-S3-WROOM-1 (U1)       │
                                   │                                │
[USB-C] ─→ [ESD] ─→ [CP2102N] ─→   │─ UART RX/TX (GPIO44/43)        │
   │        (U5)      (U9)         │                                │
   │                               │─ EN  ←── auto-reset ←── DTR    │
   │    [Q1/Q2 + R12/R13]  ──────→ │─ GPIO0 ← auto-reset ←── RTS    │
   │    [C19/C20]                  │                                │
   │                               │─ SPI ──→ [ICM-42688-P] (U2)    │
   │                               │─ PDM ──→ [PDM Mic] (U6)        │
   │                               │─ I2C ──→ [BME280] (U7)         │
   │                               │─ I2C ──→ [VEML7700] (U8)       │
   │                               │─ I2C ──→ R3/R4 → [Qwiic J3]    │
   │                               │─ GPIO ──→ [WS2812B] (D1)       │
   │                               │─ GPIO ←── [USER Btn] (SW1)     │
   │                               │─ UART ──→ [1x4 Hdr] (J4)       │
   │                               │                                │
   ↓                               └────────────────────────────────┘
[VBUS]                                         ↕
   │                                        [3V3 Rail]
   ↓                                           ↑
[Ferrite] ──→ [VBUS clean]                     │
   │               │                           │
   │          [MCP73831] ─→ [VBAT] ─→ [BAT54C] ─→ [VIN] ─→ [AP2112K] ─→ 3V3
   │           (charger)    [LiPo]    (OR-diode)              (LDO)
   │               │
   └───────────────┘ (VBUS also feeds OR-diode for USB power)

CP2102N owns USB D+/D- (Option A). ESP32-S3 native USB (GPIO19/20) freed.
Auto-reset: DTR→C19→EN, DTR→R12→Q1→GPIO0 | RTS→C20→GPIO0, RTS→R13→Q2→EN
```

---

## 5. Updated Decision Matrix

| Decision | Options | Choice | Rationale |
|----------|---------|--------|-----------|
| USB communication | Native only / **Add CP2102N** / Both | **Add CP2102N** | Driverless, auto-reset, Espressif reference design |
| Battery support | **Yes** / No | **Yes** | HAR/robot need untethered; vibration uses USB (permanent) or battery (diagnostics) |
| BOOT button | Keep / **Remove** | **Remove** | Auto-reset circuit handles boot mode |
| RESET button (SW2) | **Keep** / Remove | **Keep** | Emergency recovery safety net, $0.02 |
| Headers | 2x16 / 1x8 / **Qwiic+1x4** / None | **Qwiic + 1x4 UART** | Qwiic=I2C sensors, 1x4=UART to robot host, smallest viable footprint |
| Breakout board accessory | **Yes** / No | **Yes** | DevKit Breakout ($9.99) for developers who need full GPIO |
| PDM microphone | **Keep** / Remove | **Keep** | Sound classification, evaluate after v1.0 |
| BME280 | **Keep** / Remove | **Keep** | Altitude/environmental context |
| VEML7700 | **Keep** / Remove | **Keep** | Light context |
| Qwiic connector | **Keep** / Remove | **Keep** | Plug-and-play expansion |
| Board size | 60x26 / ~45x22 / **48×28** | **48×28mm** | Compact with M1.5 mounting holes, U1 clearance confirmed |
| Button batteries | Yes / **No** | **No** | ESP32-S3 draws 80-100mA, CR2032 max 25mA — physics says no |
| Mounting holes | **2× M1.5** (1.6mm drill) | **Added** | Left-side corners, clears U1 pins, rigid bolt-on for vibration |
| 3D case | **Design as accessory** | **Yes** | Modular: base case + snap-on mounts |
| Reference battery | **502030 or 602035 LiPo** | **TBD** | Sold as accessory pack |

---

## 6. BOM Impact Summary

| Change | Cost Impact | Component Count |
|--------|------------|-----------------|
| Add CP2102N + auto-reset + bypass | +$1.71 | +12 (1 IC, 2 BJTs, 5 caps, 3 resistors, 1 header) |
| Remove BOOT button | -$0.05 | -1 (SW2 reused as reset) |
| Remove 2x16 headers (H1+H2) | -$0.80 | -2 |
| Add 4x M2 mounting holes | $0.00 | +0 (PCB feature, no component) |
| Keep all sensors | $0.00 | +0 |
| Smaller PCB (48×28 vs 60×26) | **-$0.15** | +0 (less board area) |
| **Net change** | **+$0.56** | **+9 components** |

**Confirmed component count: 56** (was 46 in v1.0; +12 in v1.1 rework, -3 removed, +1 C21 added 2026-04-17)
New estimated BOM: ~$8.87 @ qty 500 (was ~$7.80)
Retail price: $34.99–39.99 (unchanged, margin improves with smaller PCB)

**Product line revenue model:**
| SKU | Contents | Price |
|-----|----------|-------|
| SenseCore Board | PCB only (no battery, no case, no headers) | $34.99 |
| SenseCore Kit | Board + LiPo battery + USB-C cable | $44.99 |
| SenseCore Pro Kit | Board + battery + 3D case + mount adapters | $59.99 |
| SenseCore Vibration Kit | Board + magnetic mount + bolt mount + USB cable + quick start | $49.99 |
| DevKit Breakout | Breakout board for breadboard development | $9.99 |
| LiPo Battery Pack | 502030 250mAh or 602035 350mAh | $4.99 |
| 3D Case + Mounts | Base case + wrist/clip/drone adapters | $12.99 |

---

## 7. Next Steps

1. ~~Review and confirm decisions~~ — **DONE** (2026-04-04)
2. ~~Rework schematic~~ — **DONE**: CP2102N + auto-reset + bypass caps + base resistors, H1/H2 removed, J4 added, 55 components verified
3. ~~Resize board outline~~ — **DONE**: 48×28mm, 2× M1.5 mounting holes
4. ~~PCB layout~~ — **DONE**: 55 components placed, auto-routed (795 tracks, 100 vias)
5. ~~Copper pours~~ — **DONE**: GND on Top/Inner1/Bottom, 3V3+VBUS split on Inner2
6. ~~DRC~~ — **DONE**: 0 errors
7. **Export**: Gerber + BOM + CPL for JLCPCB
8. **Order prototype**: 4-layer + SMT assembly

---

---

## 8. Pre-Fab Schematic Validation (2026-04-17)

Full pin-to-net validation of every component against datasheets and Espressif ESP32-S3-DevKitC-1 V1.1 reference design, performed via EasyEDA MCP before JLCPCB fab order.

### CRITICAL — Must Fix Before Fab

**BUG 1: ICM-42688-P (U2) VDDIO not connected to power supply**

Pin 5 (VDDIO) is wired to net `IMU_REGOUT` which connects only to C12 (1µF bypass cap to GND). There is **no connection to 3V3 or any supply rail**. The ICM-42688-P datasheet (DS-000347 §4.1) defines Pin 5 as "VDDIO — IO power supply voltage" (input, 1.71V–3.6V). Without VDDIO powered, the SPI digital interface will not function — the IMU will be completely non-responsive.

The net name `IMU_REGOUT` appears to be a naming error carried from older InvenSense IMUs (e.g. MPU-6050) which had a REGOUT pin (internal regulator output needing only a bypass cap). The ICM-42688-P has no REGOUT pin; Pin 5 is VDDIO and must be connected to the 3V3 supply rail.

| What | Expected | Actual | Status |
|------|----------|--------|--------|
| U2 Pin 5 (VDDIO) | → 3V3 + 10nF bypass | → `IMU_REGOUT` (floating, only C12 to GND) | **FAIL** |

**Fix:** Wire U2 Pin 5 to the 3V3 net. Rename `IMU_REGOUT` net to `3V3` or add a wire.

**BUG 2: ICM-42688-P missing 2.2µF bypass cap on VDD**

The datasheet (DS-000347 §4.3, Table 11) requires three external capacitors:

| Datasheet Ref | Value | Purpose | Connected To | SenseCore Status |
|---------------|-------|---------|--------------|------------------|
| C1 | 100nF X7R | VDD bypass | VDD (Pin 8) | Shared 3V3 rail caps only (no dedicated cap) |
| **C2** | **2.2µF X7R** | **VDD bulk / charge pump** | **VDD (Pin 8)** | **MISSING — not present anywhere in schematic** |
| C3 | 10nF X7R | VDDIO bypass | VDDIO (Pin 5) | C12 is 1µF (value mismatch, and net is wrong) |

The 2.2µF cap on VDD is required for internal charge pump and regulator stability. Without it, the IMU may exhibit measurement noise, erratic behavior, or fail to initialize.

**Fix:** Add a 2.2µF X7R 0402 capacitor between U2 VDD (Pin 8) and GND, placed as close to the IC as possible.

### PASSED — Verified Correct

| Check | Circuit | Result | Key Verification |
|-------|---------|--------|------------------|
| 1 | Auto-reset (Q1/Q2/C19/C20) | ~~PASS~~ **FAIL (see note)** | Netlist transcription correct, but verdict wrong. See correction below table. |
| 2 | CP2102N UART crossing | **PASS** | Pin25(RXD)→UART_TX←U1 TXD0; Pin26(TXD)→UART_RX←U1 RXD0 |
| 3 | BAT54C power OR (D3) | **PASS** | A1→VBAT, A2→VBUS, Cathode→VIN |
| 4 | AP2112K LDO (U4) | **PASS** | EN=VIN, C6(10µF) input, C8(1µF)+C9(10µF) output |
| 5 | MCP73831 charger (U3) | **PASS** | R5(2kΩ)→500mA, STAT→R8→LED |
| 6 | MSM261DGT003 mic (U6) | **PASS** | L/R→R10(0Ω)→GND (left ch), VDD→3V3 (within 1.6–3.6V) |
| 7 | BME280 (U7) | **PASS** | CSB→3V3 (I2C mode), SDO→R11→GND (addr 0x76), VDD/VDDIO→3V3 |
| 8 | VEML7700 (U8) | **PASS** | VDD→3V3 (within 2.5–3.6V), fixed addr 0x10 |
| 9 | USB-C & ESD (J1/U5) | **PASS** | CC1/CC2→5.1kΩ→GND, D+/D-→U5→U9, U5 VCC→VBUS |
| 10 | ESP32-S3 strapping pins | **PASS** | GPIO0→R14→3V3, GPIO45/46 NC (default low) |
| 11 | I2C bus (R3/R4) | **PASS** | 4.7kΩ series to Qwiic, no addr conflict (0x76, 0x10) |
| 12 | WS2812B LED (D1) | **PASS** | R7(330Ω) series, C14 bypass, DOUT NC |
| 13 | J4 UART header | **PASS** | Pin1=TX, Pin2=RX, Pin3=3V3, Pin4=GND |

> **[CORRECTION 2026-05-31 — Check 1 was a false PASS.]** The auto-reset netlist
> (DTR→R12→Q1→BOOT, RTS→R13→Q2→RESET, C19/C20 couplers) is transcribed correctly,
> but it is NOT the DevKitC topology and is NOT correct for esptool's default reset.
> DevKitC-1 (hardware/datasheet/SCH_ESP32-S3-DevKitC-1_V1.1_20220413.pdf, p.2) maps
> **DTR→Q1→EN, RTS→Q2→GPIO0** with no coupling caps. SenseCore swaps the mapping
> (**DTR→Q1→GPIO0, RTS→Q2→EN**) and adds C19/C20. Because of that swap, esptool's
> default `classic_reset` ends with EN held LOW (RTS de-asserted → Q2 ON), so the chip
> sits in reset during the SYNC loop → "no sync reply". This is the V1 bring-up
> failure root cause (BENCH-VERIFIED 2026-05-31 on COM11; hardware is good — esptool
> connects with the inverted esptool.cfg). Fix (no respin): inverted
> `firmware/esptool.cfg`. For V1.1/V2, rewire to the true DevKitC topology. Full
> analysis: test/doc/Bringup_diagnosis.md, Finding 1; same correction in
> hardware/doc/worknote_sch_V1.0.md.

### ADVISORY — Non-Blocking

1. ~~**Charging LED (D2)**~~ — **FIXED (2026-04-17)**: Rewired from CHG_STAT→R8→D2→GND (broken, no current source) to VBUS→R8→D2→CHG_STAT (correct per MCP73831 datasheet Fig 5-1).
2. **I2C pull-ups:** No external pull-ups; relies on ESP32-S3 internal ~45kΩ. Adequate for on-board sensors; may need 4.7kΩ external pull-ups if Qwiic signal integrity is poor with long cables.
3. **IMU VDDIO cap value:** C12 is 1µF; datasheet specifies 10nF. Functionally OK (larger cap works), but consider swapping to 10nF to match datasheet.

### Parts Replaced (2026-04-17) — Stock Shortage

| Ref | Original | Replacement | LCSC | Validated |
|-----|----------|-------------|------|-----------|
| U9 | CP2102N-A02-GQFN28 (C1550553) | CP2102N-A02-GQFN28R | C964632 | ✓ Pin-compatible, same family |
| U6 | MSM261D3526Z1CM (C966937) | MSM261DGT003 | C48227730 | ✓ Pin-compatible, same footprint, VDD 1.6–3.6V, SNR 64dB (was 62dB) |

---

*This document drives all subsequent hardware decisions. SenseCore V1.0 design confirmed and locked.*
