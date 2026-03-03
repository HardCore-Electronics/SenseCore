# SenseCore -- EasyEDA / LCEDA Pro Project

## Project Link

> **EasyEDA Project URL:** `<TO BE ADDED -- paste the shared project link here>`
>
> **LCEDA Pro Project ID:** `<TO BE ADDED>`

The schematic capture and PCB layout for SenseCore are maintained in
**EasyEDA (Standard) or LCEDA Professional**.  The canonical design files
live in the EasyEDA cloud; exported Gerbers, pick-and-place, and BOM
snapshots are committed to `hardware/gerbers/` after each design-rule-clean
revision.

---

## PCB Specifications

| Parameter              | Value                            |
|------------------------|----------------------------------|
| Layer count            | 4 layers                         |
| Board dimensions       | 51 mm x 23 mm                    |
| Board thickness        | 1.6 mm                           |
| Surface finish         | ENIG (Electroless Nickel / Immersion Gold) |
| Solder mask colour     | Green                            |
| Silkscreen colour      | White                            |
| Copper weight (outer)  | 1 oz (35 um)                     |
| Copper weight (inner)  | 0.5 oz (17.5 um)                 |
| Min trace/space        | 5 mil / 5 mil (0.127 mm)         |
| Min via drill          | 0.3 mm                           |
| Min via annular ring   | 0.15 mm                          |
| Impedance control      | Not required (USB 2.0 FS only)   |

---

## JLCPCB Design Rules Reference

When setting up EasyEDA design rules, use the JLCPCB 4-layer process
capabilities as the baseline.  Key constraints:

- **Minimum trace width / spacing:** 3.5 mil (standard), use 5 mil for
  margin.
- **Minimum drill size:** 0.2 mm (standard via), 0.15 mm (micro-via, extra
  cost).  Prefer 0.3 mm for standard process.
- **Board outline tolerance:** +/- 0.1 mm.
- **Solder mask bridge:** >= 0.1 mm between pads.
- **Silkscreen line width:** >= 5 mil; font height >= 30 mil for
  readability.
- **Via-in-pad:** Allowed with JLCPCB but may require via tenting or
  epoxy fill on assembly orders.  Prefer vias adjacent to pads where
  possible.
- **Panelisation:** JLCPCB adds 5 mm rails automatically; add V-score
  lines or mouse-bites if panel is self-defined.
- **Layer stackup (JLCPCB JLC04161H-7628):**
  - L1 -- Signal / Components (top copper)
  - L2 -- GND plane (inner 1)
  - L3 -- Power plane (inner 2)
  - L4 -- Signal / Components (bottom copper)
  - Prepreg: 7628 (0.2 mm between L1-L2, L3-L4)
  - Core: 1.065 mm between L2-L3

---

## Critical Layout Notes

### 1. ESP32-S3 Antenna Keepout

The ESP32-S3-WROOM-1 module has an on-board PCB antenna at one end.
A **strict keepout zone** must be maintained:

- No copper (any layer), no components, and no ground plane within the
  antenna area and at least **15 mm beyond the module edge** on the
  antenna side.
- The module antenna must overhang the board edge **or** the board must
  extend at least 15 mm past the antenna with a full ground-plane
  cutout beneath it.
- Position the module so the antenna extends past the short edge of the
  51 x 23 mm board.

### 2. ICM-42688-P IMU Placement

- Place the IMU as **close to the board centre of mass** as feasible to
  minimise lever-arm effects.
- The IMU package pad (exposed pad / pin 1 area) must have a solid,
  unbroken ground plane on L2 directly beneath it, connected with
  multiple thermal-relief vias (4 minimum, 0.3 mm drill).
- Keep high-frequency switching components (LDO, DC-DC, LEDs) at least
  **5 mm away** from the IMU to reduce mechanical coupling of
  vibration and electrical noise.
- Do **not** route high-speed or high-current traces beneath the IMU on
  any layer.

### 3. Ground Plane Integrity

- L2 should be an **unbroken GND plane** across the entire board, except
  for the antenna keepout region.  Route signals on L1, L3, and L4.
- Every IC decoupling capacitor must connect to the L2 ground plane via
  a short, fat via (0.3 mm drill) placed as close to the capacitor GND
  pad as possible (< 1 mm trace length).
- Partition noisy (USB, charge) and quiet (IMU, analog) areas by
  routing return currents carefully; avoid splits in the ground plane.

### 4. USB Type-C Differential Pair

- Route USB D+ and D- as a **90 ohm differential pair** from J1 to the
  ESP32-S3 USB pins (GPIO19 / GPIO20).
- Keep the pair length-matched to within **0.15 mm**.
- Maintain a reference ground plane (L2) directly beneath the pair for
  the entire route.
- Minimise total trace length; ideally < 25 mm.
- Place the ESD protection IC (U5, USBLC6-2SC6) directly adjacent to
  J1, before the pair routes to the SoC.
- Add the 5.1 kohm CC pull-down resistors (R1, R2) close to the
  connector CC1 and CC2 pins.

### 5. Power Distribution

- USB VBUS enters through L1 (ferrite bead), then splits to:
  - MCP73831 (U3) charge IC input.
  - AP2112K (U4) LDO input (via VBAT net, after OR-ing with battery).
- Keep high-current charge path traces >= 0.5 mm (20 mil) wide.
- Place bulk capacitors C5, C6 close to their respective IC power pins.
- The LDO output (3V3 rail) fans out to U1, U2, I2C pull-ups, and
  header pins; use a copper pour or wide (0.3 mm+) traces.

---

## File Export Checklist (before committing to repo)

1. Export **Gerber files** (RS-274X) for all layers + drill files
   (Excellon) into `hardware/gerbers/`.
2. Export **BOM** (CSV) -- cross-check with `hardware/BOM.csv`.
3. Export **Pick-and-Place / CPL** (CSV) for JLCPCB SMT assembly into
   `hardware/gerbers/`.
4. Generate a **3D model** (STEP) and place in `hardware/3d_model/`.
5. Take a **schematic PDF** snapshot and save to `hardware/schematic/`.
