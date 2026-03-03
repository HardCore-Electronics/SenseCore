# Quick Start Guide

Welcome to SenseCore -- your ESP32-S3 Motion AI development kit. This guide will have you
running gesture recognition in under five minutes.

---

## What's in the Box

| Item | Qty | Description |
|------|-----|-------------|
| SenseCore board | 1 | 51 x 23 mm Feather-format dev kit |
| USB-C cable | 1 | Data-capable USB-C to USB-A/C cable |
| Pin headers | 2 | 1x16 male headers (optional soldering) |
| Quick reference card | 1 | Pinout and basic commands |

> **Note:** SenseCore ships with demo firmware pre-loaded. No programming is required
> to complete this Quick Start.

---

## Step 1: Plug in the USB-C Cable

Connect SenseCore to your computer using the supplied USB-C cable.

```
  +---------+          USB-C cable          +----------+
  |         |  =========================>   |          |
  |   PC    |                               | SenseCore|
  |         |  <=========================   |          |
  +---------+                               +----------+
```

**Important:** Use a data-capable USB-C cable. Charge-only cables will power the board
but will not establish a serial connection. The ESP32-S3 native USB interface requires
no additional drivers on Windows 10/11, macOS, or modern Linux distributions.

---

## Step 2: Board Powers On -- LED Breathes Blue

Within one second of connecting USB, SenseCore will:

1. Power up the ESP32-S3 (the red **CHG** LED may briefly flash if a battery is attached).
2. Initialize the ICM-42688-P inertial measurement unit over SPI.
3. Begin a slow blue breathing animation on the **WS2812B** RGB LED.

The blue breathing pattern means: *"Board is healthy, IMU is ready, waiting for gestures."*

| LED Behavior | Meaning |
|---|---|
| Steady blue breathing | Idle -- ready for gestures |
| Solid red | Charging a connected LiPo battery |
| Fast white blink | Firmware is updating |
| No LED | Power issue -- see Troubleshooting |

---

## Step 3: Make Gestures -- LED Changes Color

Pick up SenseCore and try these three gestures:

### Wave (Left-Right)

Hold the board upright and wave it side to side, like waving goodbye.
The LED turns **green** when a wave is recognized.

### Circle

Draw a small circle in the air with the board. Keep it smooth and consistent.
The LED turns **purple** when a circle is recognized.

### Punch

Make a quick forward thrust, as if throwing a punch.
The LED turns **red** when a punch is recognized.

Each gesture triggers a 500 ms LED flash in the corresponding color, then the board
returns to the blue breathing idle state.

```
  Gesture Recognized!
  +------------------+
  |  Wave   -> Green |
  |  Circle -> Purple|
  |  Punch  -> Red   |
  |  Idle   -> Blue  |
  +------------------+
```

> **Tip:** Gestures are recognized most reliably when performed within about one second.
> Exaggerated or very slow movements may not match the pre-trained model.

---

## Step 4: Open Serial Monitor

To see the raw confidence scores behind each classification, open a serial terminal.

### Using Arduino IDE Serial Monitor

1. Open **Arduino IDE** (1.8.x or 2.x).
2. Select the correct COM port (it will appear as **USB JTAG/serial debug unit** or
   similar).
3. Set baud rate to **115200**.
4. Click **Open**.

### Using PlatformIO Monitor

```bash
pio device monitor -b 115200
```

### Using a Standalone Terminal (e.g., PuTTY, screen, minicom)

```bash
# Linux / macOS
screen /dev/ttyACM0 115200

# Windows -- use PuTTY or the built-in terminal
# Select the COM port shown in Device Manager under "Ports (COM & LPT)"
```

### Reading the Output

You will see a continuous stream of inference results:

```
[SenseCore] Inference Results (200 Hz, window=1.0s)
----------------------------------------------------
  wave:   0.92  ########################################
  circle: 0.03  #
  punch:  0.02  #
  idle:   0.03  #
----------------------------------------------------
  Prediction: wave (confidence: 0.92)

[SenseCore] Inference Results (200 Hz, window=1.0s)
----------------------------------------------------
  wave:   0.05  ##
  circle: 0.04  ##
  punch:  0.01
  idle:   0.90  ######################################
----------------------------------------------------
  Prediction: idle (confidence: 0.90)
```

Each inference cycle runs every 200 ms. The confidence scores for all four classes
sum to approximately 1.0. A prediction is considered valid when its confidence
exceeds **0.70** (configurable in firmware).

---

## Troubleshooting

### Board Not Detected by Computer

| Symptom | Likely Cause | Fix |
|---------|-------------|-----|
| No COM port appears | Charge-only USB cable | Try a different data-capable USB-C cable |
| COM port appears but no output | Wrong baud rate | Set to **115200** |
| COM port appears, garbled text | Baud rate mismatch | Confirm **115200 8N1** |
| Windows shows unknown device | Rare driver issue | Install the [Espressif USB driver](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-guides/usb-otg-console.html) |

### ESP32-S3 Native USB -- Driver Notes

The ESP32-S3 uses its built-in USB peripheral (not an external UART bridge chip). On most
operating systems, this works out of the box:

- **Windows 10/11:** Automatic. Appears as a COM port under *Device Manager > Ports*.
- **macOS:** Automatic. Appears as `/dev/cu.usbmodemXXXX`.
- **Linux:** Automatic. Appears as `/dev/ttyACM0`. You may need to add your user to the
  `dialout` group:

```bash
sudo usermod -aG dialout $USER
# Log out and log back in for the change to take effect
```

### LED Not Lighting

1. Confirm USB cable is data-capable and fully seated.
2. Check that the board is not in bootloader mode (hold **BOOT** while pressing **RESET**
   to exit).
3. If the **CHG** LED (red) is on but the RGB LED is off, the firmware may need
   reflashing. See the [Firmware API Reference](04_Firmware_API_Reference.md).

### No Serial Output

1. Verify the correct COM port is selected.
2. Close any other application that might be holding the port open.
3. Press the **RESET** button on SenseCore. You should see a startup banner:

```
=================================
  SenseCore v1.0.0
  ESP32-S3 N16R8
  ICM-42688-P OK
  Model: gesture_4class
=================================
```

4. If no banner appears, reflash the firmware using `idf.py flash` or the Arduino IDE.

### Low Gesture Accuracy

- Ensure you are performing gestures at a natural pace (roughly 1 second).
- Hold the board firmly; loose grip introduces noise.
- The demo model is trained for right-handed motions with the USB port facing left.
  Adjust your grip orientation accordingly.

---

## Next Steps

You have successfully run gesture recognition on SenseCore. Here is where to go next:

| Goal | Guide |
|------|-------|
| Understand the hardware in depth | [Hardware Reference](02_Hardware_Reference.md) |
| Learn how IMU data becomes ML input | [Understanding IMU Data](03_TinyML_Pipeline/Part1_Understanding_IMU_Data.md) |
| Collect your own training data | [Collecting Training Data](03_TinyML_Pipeline/Part2_Collecting_Training_Data.md) |
| Train a custom model | [Training on Edge Impulse](03_TinyML_Pipeline/Part3_Training_on_Edge_Impulse.md) |
| Deploy your model to SenseCore | [Deploying Your Model](03_TinyML_Pipeline/Part4_Deploying_Your_Model.md) |
| Build real-world projects | [Building Real Applications](03_TinyML_Pipeline/Part5_Building_Real_Applications.md) |
| Explore the firmware API | [Firmware API Reference](04_Firmware_API_Reference.md) |
| Add sensors via Qwiic | [Expanding with Qwiic](06_Expanding_with_Qwiic.md) |

---

*SenseCore Documentation -- Quick Start Guide*
