# SenseCore — Prototype Workplan: Schematic & PCB Layout

**Started: 2026-03-19 | Revised: 2026-03-21**
**Goal: Motion AI sensor platform for HAR + robotics deployment**

---

## 0. Design Evolution

| What | v0.0 (pre-work) | v1.0 (completed 2026-03-20) | v1.1 (current target) |
|------|-----------------|----------------------------|----------------------|
| Focus | IMU dev board | Multi-sensor dev board | **Deployable AI sensor** |
| Sensors | ICM-42688-P only | +mic +BME280 +VEML7700 | Same (keep all) |
| USB | Native USB only | Native USB only | **+CP2102N bridge + auto-reset** |
| Headers | 2x16 Feather | 2x16 THT (various) | **Qwiic + 1x4 UART** |
| Board size | 51x23mm (Feather) | 60x26mm (custom) | **48×28mm** |
| Buttons | USER+BOOT+RESET | USER+BOOT+RESET | **USER+RESET only** |
| Battery | JST + charger | JST + charger | Same + **reference LiPo accessory** |
| Mounting | None | None | **4x M2 holes + 3D case** |
| Components | 37 | 46 | ~55 |
| BOM cost | ~$6.50 | ~$7.80 | ~$8.30 |
| Sell price | $29.99 | $34.99–39.99 | $34.99–39.99 |

**Design principle (v1.1): Application-driven design. HAR wearable, robot/drone mounting,
and vibration monitoring / predictive maintenance are PRIMARY use cases. Every component
must justify its presence. Desk development is supported but not the design driver.**

See `SenseCore_Design_Review_V1.0.md` for full application analysis and decision rationale.

---

## 1. New Components — Selection & Justification

### 1.1 PDM Microphone: MP34DT06JTR (U6)

> **[CORRECTION 2026-05-31 — SUPERSEDED PART.]** This was the early planning
> choice. U6 on the actual V1 board is **MSM261DGT003 (LCSC C48227730)**, 64 dB SNR,
> not MP34DT06JTR (C2688619). History: MP34DT06JTR (this workplan) → MSM261D3526Z1CM
> (C966937, first schematic) → MSM261DGT003 (C48227730, pre-fab swap, final — see
> hardware/doc/worknote_sch_V1.0.md §9 and SenseCore_Design_Review_V1.0.md). All of
> firmware, README, and the design review use MSM261DGT003. The spec table below
> (pin-compatible bottom-port PDM, GPIO38/39, 3V3) still applies; only the part
> number/LCSC code changed.

| Parameter | Value |
|-----------|-------|
| Part | ST MP34DT06JTR |
| LCSC | C2688619 |
| Package | HLGA 3.35 × 2.50 × 0.98 mm, bottom-port |
| Interface | PDM (1-bit, clock + data) |
| SNR | 64 dB |
| Sensitivity | -26 dBFS |
| Supply | 1.64–3.6 V (runs directly on 3V3) |
| Current | ~650 µA |
| Cost | ~$0.40–0.60 |

**Why MP34DT06JTR:**
- Same mic used on Arduino Nano 33 BLE Sense Rev2 — proven for TinyML audio
- Bottom-port: sound hole in PCB, component on top — easy JLCPCB assembly
- PDM interface native on ESP32-S3 I2S peripheral
- Cheapest quality PDM mic on LCSC

**GPIO Assignment:**
- PDM CLK → **GPIO38** (currently NC on H2, verified available on WROOM-1-N16R8)
- PDM DATA → **GPIO39** (currently NC on H2, verified available on WROOM-1-N16R8)

**Why GPIO38/39:** These GPIOs are available on the N16R8 module (Octal SPI uses GPIO26–37 only). Using these avoids sacrificing any existing header pin. They were previously marked NC on H2.9–H2.15.

**Supporting components:**
| Ref | Value | Package | Purpose |
|-----|-------|---------|---------|
| C13 | 100nF 0402 | C1525 | U6 VDD bypass |
| R10 | 0Ω 0402 (or direct wire) | — | L/R select: tie to GND → left channel (DATA on rising CLK edge) |

### 1.2 Environmental Sensor: BME280 (U7)

| Parameter | Value |
|-----------|-------|
| Part | Bosch BME280 |
| LCSC | C92489 |
| Package | LGA 2.5 × 2.5 × 0.93 mm |
| Interface | I2C (shared bus with Qwiic), address 0x76 (SDO→GND) or 0x77 (SDO→3V3) |
| Measures | Temperature (±1°C), humidity (±3% RH), pressure (±1 hPa) |
| Supply | 1.71–3.6 V |
| Current | 3.6 µA @ 1 Hz measurement |
| Cost | ~$1.00–1.50 |

**Why BME280 over BME688:**
- BME688 adds gas sensor (VOC) but costs $5+ → BOM impact too high
- BME280 at ~$1 covers the 3 most useful environmental parameters
- BME688 can be added externally via Qwiic for users who need gas sensing
- BME280 has wider LCSC stock availability
- **Vibration monitoring bonus**: Temperature context lets anomaly detection models
  distinguish thermal-induced vibration shifts from real mechanical faults — a key
  differentiator over bare accelerometer modules

**GPIO Assignment:** None — shares existing I2C bus (GPIO3 SDA, GPIO4 SCL)

**I2C Address:** 0x76 (SDO pin tied to GND via R11)

**Supporting components:**
| Ref | Value | Package | Purpose |
|-----|-------|---------|---------|
| C14 | 100nF 0402 | C1525 | U7 VDD bypass |
| R11 | 10kΩ 0402 | — | SDO pull-down → I2C address 0x76 |

### 1.3 Light / Proximity Sensor: VEML7700 (U8)

| Parameter | Value |
|-----------|-------|
| Part | Vishay VEML7700 |
| LCSC | C2837177 |
| Package | OPLGA 6.8 × 2.35 × 3.0 mm (top-facing, requires optical window) |
| Interface | I2C, fixed address 0x10 |
| Measures | Ambient light (0–120,000 lux), 16-bit resolution |
| Supply | 2.5–3.6 V |
| Current | ~45 µA active |
| Cost | ~$0.50–0.80 |

**Why VEML7700 over APDS-9960:**
- APDS-9960 has gesture/proximity/color but needs IR LED emitter → more BOM, more power, more PCB space
- VEML7700 is a pure ambient light sensor — simpler, smaller, cheaper
- Ambient light is useful for: display brightness control, day/night detection, light anomaly ML
- For proximity/gesture, the IMU already handles motion; adding IR gesture is scope creep
- If users need APDS-9960, they can add it via Qwiic

**Alternative consideration:** If VEML7700 stock is limited, substitute **BH1750FVI** (I2C address 0x23/0x5C, similar specs, wider availability on LCSC, cost ~$0.30). Both are drop-in replacements at schematic level.

**GPIO Assignment:** None — shares existing I2C bus

**Supporting components:**
| Ref | Value | Package | Purpose |
|-----|-------|---------|---------|
| C15 | 100nF 0402 | C1525 | U8 VDD bypass |

---

## 2. Schematic Changes — Step by Step

### 2.1 What Does NOT Change

These zones/circuits are proven and stay identical:
- **Zone A**: USB-C + ESD protection (J1, U5, R1, R2) — no change
- **Zone B**: Power (charger + LDO) (U3, U4, D2, D3, L1, all power caps/resistors) — no change
- **Zone C**: ESP32-S3 MCU (U1, SW2, SW3, C1, C9, R9, C10) — no change except 2 new net labels on GPIO38/39
- **Zone E**: Connectors & Headers (J2, J3, H1, H2, R3, R4) — H2 pin 9/10 change from NC to PDM signals

### 2.2 Zone D Expansion: "Sensors & Peripherals"

Current Zone D contains: U2 (IMU), D1 (WS2812B), SW1 (user button), and their passives.

**Add to Zone D (or create Zone F "Environmental Sensors" if space is tight on schematic):**

#### 2.2.1 PDM Microphone Subcircuit (U6)

```
3V3 ──┬── C13 (100nF) ── GND
      │
      └── U6 VDD (pin 1)
          U6 GND (pin 3) ── GND
          U6 CLK (pin 4) ←── net label "MIC_CLK" ←── GPIO38
          U6 DOUT (pin 2) ──→ net label "MIC_DATA" ──→ GPIO39
          U6 L/R (pin 5) ── R10 (0Ω) ── GND    (left channel select)
```

**Schematic notes to add near U6:**
```
NOTE: Bottom-port mic — requires
Ø1.0mm sound hole in PCB beneath.
Keep ≥2mm clearance from board edge.
No copper pour under acoustic port.
```

#### 2.2.2 BME280 Subcircuit (U7)

```
3V3 ──┬── C14 (100nF) ── GND
      │
      └── U7 VDD (pin 8)
          U7 VDDIO (pin 5) ── 3V3
          U7 GND (pins 1, 7) ── GND
          U7 SDI/SDA (pin 3) ── net label "I2C_SDA"
          U7 SCK/SCL (pin 2) ── net label "I2C_SCL"
          U7 SDO (pin 4) ── R11 (10kΩ) ── GND    (I2C addr = 0x76)
          U7 CSB (pin 6) ── 3V3    (I2C mode select: CSB HIGH = I2C)
```

**Schematic notes to add near U7:**
```
I2C address: 0x76 (SDO=GND)
CSB=HIGH selects I2C mode
Do not place under ESP32-S3 module
(heat from MCU affects temp reading)
```

#### 2.2.3 VEML7700 Subcircuit (U8)

```
3V3 ──┬── C15 (100nF) ── GND
      │
      └── U8 VCC (pin 6)
          U8 GND (pin 3) ── GND
          U8 SDA (pin 1) ── net label "I2C_SDA"
          U8 SCL (pin 4) ── net label "I2C_SCL"
          U8 INT (pin 2) ── NC    (interrupt not used in v1.0; can route to a GPIO later)
```

**Schematic notes to add near U8:**
```
I2C address: 0x10 (fixed)
Place near board edge, sensor window
facing up. No silkscreen/solder mask
over optical aperture.
```

### 2.3 ESP32-S3 GPIO Updates (Zone C)

Add 2 new net labels to U1:
```
U1 GPIO38 (pin 31) → net label "MIC_CLK"     (was NC)
U1 GPIO39 (pin 32) → net label "MIC_DATA"    (was NC)
```

Remove the NC/no-connect flags on these two pins.

### 2.4 Header H2 Updates (Zone E)

Two NC pins on H2 now carry PDM signals internally but remain available on the header for advanced users who want to tap the raw PDM lines or repurpose them:

| Pin | Pre-work (v0.0) | v1.0 |
|-----|------|------|
| H2.9 | NC | MIC_CLK (GPIO38) — shared with mic |
| H2.10 | NC | MIC_DATA (GPIO39) — shared with mic |
| H2.11–15 | NC | NC (unchanged) |

**Decision: expose or not?** Recommend: YES, expose on headers. Users who don't use the mic can repurpose GPIO38/39 for other functions. Add a solder jumper (SJ1) to disconnect mic CLK if the user wants to use GPIO38 exclusively as a general GPIO. This is optional — can be skipped in v1.0 to keep PCB simple.

### 2.5 I2C Bus Considerations

Pre-work had only the Qwiic connector on the I2C bus (external devices).
v1.0 adds 2 on-board I2C devices:

| Device | Address | Bus |
|--------|---------|-----|
| BME280 (U7) | 0x76 | I2C_SDA / I2C_SCL |
| VEML7700 (U8) | 0x10 | I2C_SDA / I2C_SCL |
| ICM-42688-P (U2) | N/A | SPI (separate bus, no conflict) |
| Qwiic external | User-defined | I2C_SDA / I2C_SCL |

**No address conflicts.** Existing 4.7kΩ pull-ups (R3, R4) are sufficient for 3 devices on a short bus.

**Potential conflict**: If user connects an external BME280 via Qwiic, it defaults to 0x76 → conflict with on-board BME280. Mitigation: Document the on-board address in README and pin reference. Users can change external BME280 to 0x77 by pulling its SDO HIGH.

### 2.6 Updated Complete I/O Map

| GPIO | Pre-work (v0.0) Function | v1.0 Function | Change |
|------|---------------|---------------|--------|
| GPIO0 | BOOT button | BOOT button | — |
| GPIO1 | A0 (header) | A0 (header) | — |
| GPIO2 | A1 (header) | A1 (header) | — |
| GPIO3 | I2C SDA | I2C SDA (now shared with BME280 + VEML7700) | Connected to more devices |
| GPIO4 | I2C SCL | I2C SCL (now shared with BME280 + VEML7700) | Connected to more devices |
| GPIO5 | User button | User button | — |
| GPIO6 | IMU SPI CS | IMU SPI CS | — |
| GPIO7–8 | Header | Header | — |
| GPIO9–11 | IMU SPI | IMU SPI | — |
| GPIO12–13 | IMU INT | IMU INT | — |
| GPIO14–18 | Header | Header | — |
| GPIO19–20 | USB D-/D+ | USB D-/D+ | — |
| GPIO21 | Header | Header | — |
| GPIO26–37 | Flash/PSRAM | Flash/PSRAM | — |
| **GPIO38** | **NC** | **MIC_CLK (PDM)** | **NEW** |
| **GPIO39** | **NC** | **MIC_DATA (PDM)** | **NEW** |
| GPIO40–42 | NC | NC (reserve for v3.0) | — |
| GPIO43–44 | UART TX/RX | UART TX/RX | — |
| GPIO45–47 | Header | Header | — |
| GPIO48 | WS2812B LED | WS2812B LED | — |

**Total GPIOs consumed: 22 (was 20)**
**Available user GPIOs on headers: 17 (unchanged)**
**Remaining unused GPIOs: 3 (GPIO40, 41, 42)**

---

## 3. PCB Layout Plan

### 3.1 Board Size Decision

**Revised 2026-03-21:** 51 × 23 mm (Feather standard) is **not feasible**.

**Why it doesn't fit:**
The ESP32-S3-WROOM-1 module (25.5 × 18.0 mm) fills the entire 23mm board width
between headers, leaving zero routing space alongside. Combined with 15mm antenna
keepout, only ~100 mm² of usable top-side area remains outside the module — but
connectors, sensors, and switches need ~170 mm² minimum. Even the 55 × 23 mm fallback
is too tight (antenna keepout + sensors still exceed available space).

**Decision (revised 2026-03-21): 60 × 26 mm** — custom form factor, no ecosystem dependency.

Feather compatibility (16mm row spacing) was abandoned because the WROOM-1 module
(18mm wide) physically exceeds the 16mm header spacing, creating unavoidable DRC
conflicts. SenseCore's onboard sensors make FeatherWing shields redundant.

**New form factor:**
- Board: 60 × 26 mm
- Headers: 2×16 at 2.54mm pitch, **20.32mm (0.8") row spacing**
- Breadboard compatible (0.8" = 8 holes between rows)
- WROOM-1 fits cleanly (18mm < 20.32mm, 1.16mm clearance per side)
- Qwiic/STEMMA QT connector for expansion (no shield ecosystem needed)
- Positions SenseCore as its own product line, not a Feather clone

### 3.2 Sensor Placement Strategy

```
                         USB-C Port
                     +---[  USB  ]---+
                     |               |
                     | [U5] [L1]     |        ← Zone A: USB/ESD (unchanged)
                     |               |
                     | [U3]   [U4]   |        ← Zone B: Power (unchanged)
                     | [D3]   [D2]   |
                     |               |
                     |  +---------+  |
                     |  |  ESP32  |  |        ← Zone C: MCU (unchanged)
                     |  |  S3     |  |
                     |  | WROOM-1 |  |
                     |  +---------+  |
                     |               |
                     | [U2 IMU]      |        ← Zone D: Sensors (expanded)
                     |          [U8] |        ← VEML7700 near board edge, sensor up
                     | [U7]    [D1]  |        ← BME280 away from MCU heat
                     | [SW1]         |
                     | [U6 MIC ◉]   |        ← Mic near bottom edge, sound hole below
                     +-------+-------+
                             |
                          [Qwiic J3]
```

### 3.3 Critical Placement Rules

**U6 (PDM Microphone):**
- Bottom-port mic: place on TOP side, drill **Ø1.0 mm sound hole** through PCB directly under the acoustic port
- No copper pour (any layer) within 1mm radius of the sound hole
- Keep ≥3 mm from board edge vibration sources
- Place away from the WS2812B LED and buttons (mechanical noise sources)
- Orientation: acoustic port centered over PCB hole

**U7 (BME280):**
- **CRITICAL: Place away from ESP32-S3 module** — MCU generates heat that affects temperature readings
- Ideal: near board bottom edge, as far from U1 as possible
- If possible, add thermal isolation: a small milled slot or reduced copper pour between U7 and U1
- Pressure sensor port faces up — no components or silkscreen directly above

**U8 (VEML7700):**
- Optical sensor must face upward with clear view — no silkscreen or solder mask over the sensing aperture
- Place at board edge for maximum light exposure
- Defined optical window in solder mask (opening over the sensor photodiode area)
- Keep ≥5mm from the WS2812B LED (D1) to avoid light contamination in measurements

**U2 (ICM-42688-P) — unchanged rule:**
- Near board center of mass
- Solid GND plane underneath on L2
- No switching components within 5mm

### 3.4 PCB Layer Stackup (unchanged)

| Layer | Function |
|-------|----------|
| L1 (Top) | Signal + component placement |
| L2 | GND plane (solid, unbroken under IMU and mic) |
| L3 | Power (3V3, VIN, VBUS) |
| L4 (Bottom) | Signal (routing overflow) |

**L2 GND integrity:** Ensure continuous GND plane under U2 (IMU) AND U6 (mic). PDM mic requires solid ground reference for low-noise operation.

### 3.5 Routing Priority

| Priority | Signal | Constraint |
|----------|--------|------------|
| 1 (highest) | USB D+/D- | 90Ω diff pair, length-matched ±0.15mm, < 25mm (unchanged) |
| 2 | IMU SPI (MOSI/MISO/SCK/CS) | Keep short (< 30mm), matched impedance, GND plane intact under traces (unchanged) |
| 3 (new) | PDM MIC_CLK / MIC_DATA | Keep short (< 15mm), route away from switching noise. CLK trace should not run parallel to SPI traces. |
| 4 | I2C SDA/SCL | Low speed, tolerant. Route to BME280 and VEML7700 daisy-chain style from existing pull-up resistors R3/R4. |
| 5 | Power (3V3, VBUS, VBAT, VIN) | Wide traces (≥ 0.3mm), via stitching to L2 GND near LDO. (unchanged) |
| 6 | GPIO headers | Last priority, fill remaining space. |

### 3.6 Sound Hole Specification (NEW)

For the PDM microphone bottom port:

| Parameter | Value |
|-----------|-------|
| Hole type | Non-plated through-hole (NPTH) |
| Diameter | 1.0 mm |
| Location | Centered under U6 acoustic port (check datasheet for exact offset) |
| Keepout | No copper on any layer within 0.5mm radius of hole edge |
| Solder mask | Open on bottom side around the hole (Ø2.0mm opening) |

In LCEDA Pro: use a **mechanical hole** (not a via), set to NPTH, Ø1.0mm.

### 3.7 VEML7700 Optical Window (NEW)

Define a solder mask opening over the VEML7700 photodiode area:

| Parameter | Value |
|-----------|-------|
| Solder mask opening | Match sensor window dimensions from datasheet (~2.0 × 1.5mm) |
| Silkscreen | No text/graphics over the optical window |
| Copper | No copper under the sensor window on any layer (blocks light) |
| Component clearance | No tall components within 3mm that could shadow the sensor |

---

## 4. Updated BOM (v1.0 additions vs. pre-work)

### New Components (10 parts added)

| Ref | Value | Package | LCSC | Cost | Zone |
|-----|-------|---------|------|------|------|
| U6 | MSM261DGT003 (was MP34DT06JTR) | HLGA 3.35×2.50 | C48227730 (was C2688619) | $0.50 | D |
| U7 | BME280 | LGA 2.5×2.5 | C92489 | $1.20 | D |
| U8 | VEML7700 | OPLGA 6.8×2.35 | C2837177 | $0.60 | D |
| C13 | 100nF 0402 | 0402 | C1525 | $0.01 | D |
| C14 | 100nF 0402 | 0402 | C1525 | $0.01 | D |
| C15 | 100nF 0402 | 0402 | C1525 | $0.01 | D |
| R10 | 0Ω 0402 | 0402 | — | $0.01 | D |
| R11 | 10kΩ 0402 | 0402 | — | $0.01 | D |
| — | Sound hole (NPTH) | Ø1.0mm | — | $0.00 | — |
| — | Solder mask window | — | — | $0.00 | — |

**Delta BOM cost: ~$2.35**
**Total BOM v1.0: ~$8.85** (was $6.50)

### Updated Total Component Count

| Category | Pre-work (v0.0) | v1.0 | Delta |
|----------|------|------|-------|
| ICs | 5 | 8 | +3 |
| Connectors | 3 | 3 | 0 |
| Headers | 2 | 2 | 0 |
| LEDs | 2 | 2 | 0 |
| Diodes | 1 | 1 | 0 |
| Switches | 3 | 3 | 0 |
| Resistors | 9 | 11 | +2 |
| Capacitors | 12 | 15 | +3 |
| Inductors | 1 | 1 | 0 |
| Mechanical | 0 | 1 (sound hole) | +1 |
| **Total** | **37** | **47** | **+10** |

---

## 5. Verification Checklist (Before Ordering Prototypes)

### 5.1 Schematic Review (ERC must pass with 0 errors)

- [ ] U6 (mic): VDD → 3V3, GND → GND, CLK → GPIO38, DATA → GPIO39, L/R → GND
- [ ] U7 (BME280): VDD & VDDIO → 3V3, GND → GND, SDA → I2C_SDA, SCL → I2C_SCL, SDO → R11 → GND, CSB → 3V3
- [ ] U8 (VEML7700): VCC → 3V3, GND → GND, SDA → I2C_SDA, SCL → I2C_SCL, INT → NC flag
- [ ] C13, C14, C15 each placed adjacent to their IC with short traces to GND
- [ ] No I2C address conflicts: IMU on SPI (no I2C addr), BME280 = 0x76, VEML7700 = 0x10
- [ ] GPIO38/39 NC flags removed, replaced with MIC_CLK/MIC_DATA net labels
- [ ] No new connections to existing power or signal nets beyond I2C and 3V3/GND
- [ ] All existing pre-work circuits unchanged (diff the netlist to confirm)

### 5.2 PCB Layout Review (DRC must pass)

- [ ] Board outline: 60 × 26 mm (custom, headers at 20.32mm/0.8" row spacing)
- [ ] Sound hole (NPTH Ø1.0mm) centered under U6 acoustic port
- [ ] No copper within 0.5mm of sound hole on any layer
- [ ] GND plane (L2) solid and continuous under U2 (IMU) and U6 (mic)
- [ ] BME280 placed ≥10mm from ESP32-S3 module edge (thermal isolation)
- [ ] VEML7700 at board edge, no silkscreen/solder mask over optical window
- [ ] VEML7700 ≥5mm from WS2812B LED
- [ ] PDM traces (MIC_CLK, MIC_DATA) < 15mm, not parallel to SPI traces
- [ ] I2C traces routed daisy-chain from R3/R4 pull-ups → U7 → U8 → J3 (Qwiic)
- [ ] Antenna keepout zone (15mm beyond ESP32-S3 module edge) still clear
- [ ] USB D+/D- diff pair unchanged
- [ ] All new components on top side (single-side SMT maintained)
- [ ] Header row spacing: 20.32mm (0.8"), breadboard compatible
- [ ] All LCSC parts verified in stock before ordering

### 5.3 LCSC Part Availability Check

Run before finalizing BOM:
- [ ] C48227730 — MSM261DGT003 (mic, final part; was C2688619 MP34DT06JTR) — check stock ≥ 100 pcs
- [ ] C92489 — BME280 — check stock ≥ 100 pcs (this part has occasional shortages)
- [ ] C2837177 — VEML7700 — check stock ≥ 100 pcs
- [ ] If BME280 out of stock: substitute **BMP280** (C83291, pressure+temp only, no humidity, same pinout, $0.60). Trade-off: lose humidity sensing.
- [ ] If VEML7700 out of stock: substitute **BH1750FVI** (I2C 0x23, similar specs, widely available, ~$0.30). Check footprint compatibility.

---

## 6. Execution Timeline

| Day | Task | Output |
|-----|------|--------|
| 1 | Check LCSC stock for all 3 new sensors. Confirm or substitute. | Final part selection |
| 1 | Find/create LCEDA Pro symbols + footprints for U6, U7, U8 | Library parts ready |
| 2 | Add sensor subcircuits to schematic Zone D (or new Zone F) | Updated schematic |
| 2 | Update net labels on U1 GPIO38/39 | — |
| 2 | Run ERC → fix all errors | Clean ERC |
| 3 | Export updated netlist → compare with pre-work to verify only intended changes | Verified netlist |
| 3 | Begin PCB layout: place U6, U7, U8 on board | Component placement |
| 4 | Route new I2C traces (daisy-chain), PDM traces, power/GND | Routing complete |
| 4 | Add sound hole (NPTH), solder mask window for VEML7700 | Mechanical features |
| 5 | Run DRC → fix all violations | Clean DRC |
| 5 | Visual review: check clearances, GND plane integrity, antenna keepout | — |
| 5 | Export Gerber, BOM, CPL for JLCPCB | Production files |
| 6 | Upload to JLCPCB, verify parts, place order (5–10 units) | Order placed |
| 7–14 | Wait for JLCPCB fabrication + shipping (~7–10 days to NL) | — |
| 15 | Receive prototypes → visual inspection + power-on test | Boards in hand |
| 15–18 | Sensor bring-up: mic, BME280, VEML7700 (one per day) | All sensors verified |
| 19–20 | Update firmware: add drivers, update I2C scan, add sensor demo mode | Working firmware |

**Total: ~20 working days from start to validated prototype**

---

## 7. Firmware Tasks (After Hardware Validation)

Not in scope for this workplan, but dependencies to track:

| Task | Priority | Estimate |
|------|----------|----------|
| PDM mic driver (ESP-IDF I2S PDM RX mode) | High | 2 days |
| BME280 I2C driver (or use existing esp-idf-lib) | High | 1 day |
| VEML7700 I2C driver | Medium | 1 day |
| Audio keyword detection demo (Edge Impulse) | High | 3 days |
| Environmental monitoring demo (log + visualize) | Medium | 1 day |
| Multi-sensor fusion demo (IMU + mic + env) | Medium | 2 days |
| Update I2C bus scan in boot sequence (detect on-board devices) | Low | 0.5 day |
| Update Arduino examples (add mic + env examples) | Medium | 2 days |
| Update bilingual docs for new sensors | Medium | 3 days |

---

## 8. Risk Items

| Risk | Likelihood | Mitigation |
|------|-----------|------------|
| Board size too tight for WROOM-1 + sensors | Confirmed | Resolved: 60×26mm custom form factor, 0.8" row spacing. Feather abandoned — WROOM incompatible. |
| BME280 out of stock on LCSC | Medium | Substitute BMP280 (no humidity, same footprint, cheaper). |
| PDM mic acoustic performance poor due to PCB coupling | Low | Ensure GND plane under mic, no vias near sound hole, add isolation slot if needed. |
| BME280 temp reading affected by ESP32-S3 heat | Medium | Place ≥10mm from MCU. Test in prototype. If still affected, add thermal relief slot in v2.1. |
| VEML7700 light reading contaminated by WS2812B LED | Low | Place ≥5mm apart. In firmware, turn off LED during light measurement if needed. |
| I2C bus issues with 3+ devices | Very Low | Short traces, 4.7kΩ pull-ups sufficient. ESP32-S3 I2C well-proven with multiple devices. |

---

*SenseCore v1.0 — HardCore Electronics — CERN-OHL-S-2.0*
