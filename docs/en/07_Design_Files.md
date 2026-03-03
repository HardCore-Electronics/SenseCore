# Design Files

SenseCore is an open hardware project. All design files are available for reference,
modification, and manufacturing.

---

## Available Files

| File | Format | Description | Location |
|------|--------|-------------|----------|
| Schematic | PDF | Full circuit schematic | `hardware/schematic/SenseCore_v1.0_Schematic.pdf` |
| Schematic source | EasyEDA JSON | Editable schematic | EasyEDA project (see link below) |
| PCB layout | EasyEDA JSON | Editable PCB design | EasyEDA project (see link below) |
| Gerber files | ZIP (Gerber RS-274X) | For PCB manufacturing | `hardware/gerber/SenseCore_v1.0_Gerber.zip` |
| BOM | CSV | Bill of materials with part numbers | `hardware/bom/SenseCore_v1.0_BOM.csv` |
| 3D model | STEP | Mechanical 3D model for enclosure design | `hardware/3d/SenseCore_v1.0.step` |
| 3D enclosure | STL | Printable enclosure and wrist mount | `hardware/3d/enclosure/` |
| Pick and place | CSV | Component placement for assembly | `hardware/assembly/SenseCore_v1.0_CPL.csv` |

---

## Schematic PDF

The schematic is organized into the following sections:

| Sheet | Contents |
|-------|----------|
| 1 | ESP32-S3-WROOM-1 (N16R8) and decoupling |
| 2 | USB-C connector, ESD protection, CC resistors |
| 3 | Power: MCP73831 LiPo charger, AP2112K-3.3 regulator |
| 4 | ICM-42688-P IMU and SPI connections |
| 5 | Qwiic I2C, WS2812B LED, buttons, headers |

**File:** `hardware/schematic/SenseCore_v1.0_Schematic.pdf`

> **Note:** If the PDF link is not yet available in this repository, the schematic can be
> viewed and exported directly from the EasyEDA project.

---

## Bill of Materials (BOM)

### Key Components

| Ref | Component | Package | Value/Part Number | Qty | Notes |
|-----|-----------|---------|------------------|-----|-------|
| U1 | ESP32-S3-WROOM-1-N16R8 | Module | ESP32-S3-WROOM-1-N16R8 | 1 | 16MB Flash, 8MB PSRAM |
| U2 | ICM-42688-P | LGA-14 (2.5x3mm) | ICM-42688-P | 1 | 6-axis IMU |
| U3 | MCP73831T-2ACI/OT | SOT-23-5 | MCP73831 | 1 | LiPo charger |
| U4 | AP2112K-3.3TRG1 | SOT-23-5 | AP2112K-3.3 | 1 | 3.3V LDO regulator |
| U5 | TPD2E2U06DCKR | SOT-363 | TPD2E2U06 | 1 | USB ESD protection |
| D1 | WS2812B | 5050 | WS2812B | 1 | RGB LED |
| J1 | USB-C receptacle | Mid-mount | USB-C 16P | 1 | USB connector |
| J2 | JST-SH 4-pin | 1mm pitch | Qwiic connector | 1 | I2C expansion |
| J3 | JST-PH 2-pin | 2mm pitch | Battery connector | 1 | LiPo battery |
| SW1 | Tactile switch | 3x4mm | RESET | 1 | Hardware reset |
| SW2 | Tactile switch | 3x4mm | USER/BOOT | 1 | User button / boot select |

### Passive Components Summary

| Type | Values | Package | Qty |
|------|--------|---------|-----|
| Capacitors | 100nF, 1uF, 10uF, 10nF | 0402 / 0603 | ~15 |
| Resistors | 5.1k, 4.7k, 10k, 2k, 330R | 0402 | ~12 |
| Schottky diodes | BAT54S | SOT-23 | 2 |
| LED (red) | Charge indicator | 0402 | 1 |

**Full BOM:** `hardware/bom/SenseCore_v1.0_BOM.csv`

---

## EasyEDA Project

The schematic and PCB layout were designed in EasyEDA (LCSC/JLCPCB's free EDA tool).

**Project link:** *(placeholder -- add your public EasyEDA project URL here)*

```
https://oshwlab.com/your-username/sensecore-v1
```

### Opening the Project

1. Go to the project link above.
2. Click **Open in Editor** to view the design in EasyEDA.
3. To modify: click **Clone** to create your own copy.

### Exporting from EasyEDA

| Export | Menu Path | Format |
|--------|-----------|--------|
| Schematic PDF | File > Export > PDF | PDF |
| Gerber files | Fabrication > Generate Gerber | ZIP |
| BOM | Fabrication > Generate BOM | CSV |
| Pick & Place | Fabrication > Generate CPL | CSV |
| 3D Model | 3D View > Export STEP | STEP |

---

## 3D Model (STEP)

The STEP file includes the complete board model with all major components, suitable for:

- Designing custom enclosures in CAD software (Fusion 360, FreeCAD, SolidWorks).
- Checking mechanical clearances with Feather Wings.
- 3D printing mounts and brackets.

**File:** `hardware/3d/SenseCore_v1.0.step`

### Printable Enclosure Files

| File | Description |
|------|-------------|
| `enclosure_top.stl` | Top cover with LED and button cutouts |
| `enclosure_bottom.stl` | Bottom base with mounting features |
| `wrist_mount.stl` | 20mm watch strap bracket adapter |
| `machine_mount.stl` | M2.5 bolt-on bracket for vibration monitoring |

**Directory:** `hardware/3d/enclosure/`

Print settings: 0.2 mm layer height, PLA or PETG, no supports needed.

---

## Gerber Files

Manufacturing-ready Gerber files are provided for PCB fabrication.

**File:** `hardware/gerber/SenseCore_v1.0_Gerber.zip`

### PCB Specifications

| Parameter | Value |
|-----------|-------|
| Layers | 4 |
| Dimensions | 51 x 23 mm |
| Thickness | 1.6 mm |
| Copper weight | 1 oz (outer), 0.5 oz (inner) |
| Surface finish | HASL or ENIG |
| Min trace/space | 5 mil / 5 mil |
| Min drill | 0.2 mm |
| Impedance control | Not required |

### Ordering from JLCPCB

1. Go to [https://jlcpcb.com/](https://jlcpcb.com/).
2. Click **Order Now** and upload the Gerber ZIP.
3. Use default settings (or match the specs above).
4. For assembly: upload the BOM CSV and CPL CSV under **SMT Assembly**.

---

## How to Modify the Design

### Making Changes

1. Clone the EasyEDA project (see above).
2. Make your modifications to the schematic or PCB.
3. Run DRC (Design Rule Check) to verify no errors.
4. Export new Gerber files for manufacturing.

### Contributing Changes Back

If you improve the design and want to share:

1. Fork the SenseCore repository on GitHub.
2. Export your updated design files.
3. Place them in the `hardware/` directory.
4. Submit a pull request with a description of your changes.

### Common Modifications

| Modification | Difficulty | Notes |
|-------------|-----------|-------|
| Change LiPo charge current | Easy | Replace RPROG resistor (R3) |
| Add a second Qwiic connector | Easy | Route to same I2C bus |
| Replace IMU with different sensor | Medium | Requires schematic + PCB changes |
| Add micro-SD card slot | Medium | Requires available GPIOs |
| Change form factor from Feather | Hard | Full PCB redesign |

---

## License

SenseCore hardware design files are released under the
**CERN Open Hardware License v2 - Permissive (CERN-OHL-P)**.

You are free to:
- Study, modify, and distribute the design.
- Manufacture and sell boards based on this design.
- Use the design in commercial products.

The only requirement is to include the license notice in distributed design files.

---

*SenseCore Documentation -- Design Files*
