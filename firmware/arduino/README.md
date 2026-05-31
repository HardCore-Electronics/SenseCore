# SenseCore — Arduino Examples

Arduino example sketches for the **SenseCore** board (ESP32-S3 multi-sensor AI dev kit:
ICM-42688-P IMU, MSM261DGT003 PDM mic, BME280 environmental sensor, VEML7700 light sensor).

---

## Board Setup

### 1. Install the arduino-esp32 core

In the Arduino IDE, open **File → Preferences** and add the following URL to
**Additional Board Manager URLs**:

```
https://espressif.github.io/arduino-esp32/package_esp32_index.json
```

Then open **Tools → Board → Boards Manager**, search for **esp32**, and install
the **esp32 by Espressif Systems** package (v2.x or v3.x).

### 2. Select the board

- **Tools → Board → ESP32 Arduino → ESP32-S3 Dev Module**

### 3. Board settings

| Setting              | Value            |
|----------------------|------------------|
| USB CDC On Boot      | **Enabled**      |
| Flash Size           | **16MB**         |
| PSRAM                | **OPI PSRAM**    |
| Upload Speed         | 921600           |
| Partition Scheme     | Default (or custom) |

### 4. Required libraries

Install via **Sketch → Include Library → Manage Libraries**:

- **Adafruit NeoPixel** — for the WS2812B LED on GPIO 48
- **Adafruit BME280 Library** — for the on-board BME280 sensor (I2C, addr 0x76)
- **DFRobot_VEML7700** or **Adafruit VEML7700** — for the on-board light sensor (I2C, addr 0x10)

The ESP32 BLE and I2S libraries (`BLEDevice`, `BLEHIDDevice`, `I2S`, etc.) are included with
the arduino-esp32 core and do not need separate installation.

---

## Pin Map

| Function       | GPIO | Notes                        |
|----------------|------|------------------------------|
| IMU SPI MOSI   | 11   |                              |
| IMU SPI MISO   | 10   |                              |
| IMU SPI SCK    | 9    |                              |
| IMU SPI CS     | 6    |                              |
| IMU INT1       | 13   | Interrupt (not used in demos)|
| IMU INT2       | 12   | Interrupt (not used in demos)|
| PDM Mic CLK    | 38   | MSM261DGT003 clock               |
| PDM Mic DATA   | 39   | MSM261DGT003 data (left ch)      |
| WS2812B LED    | 48   | Single NeoPixel              |
| User button    | 5    | Active low, internal pull-up |
| I2C SDA        | 3    | Shared: BME280 + VEML7700 + Qwiic |
| I2C SCL        | 4    | Shared: BME280 + VEML7700 + Qwiic |

**On-board I2C devices:**

| Device | Address | Function |
|--------|---------|----------|
| BME280 | 0x76 | Temperature, humidity, pressure |
| VEML7700 | 0x10 | Ambient light (lux) |

---

## Examples

### 1. `basic_imu` — Basic IMU Reading

Reads 6-axis accelerometer and gyroscope data from the ICM-42688-P over SPI
and prints to Serial at 50 Hz in Arduino Serial Plotter format.

- Verifies WHO_AM_I register
- Configures 200 Hz ODR, ±16 g accel, ±2000 dps gyro
- Includes SPI register read/write helper functions

### 2. `gesture_demo` — Gesture Recognition Demo

Simple threshold-based gesture detection with visual feedback on the WS2812B LED.

Detects: shake, tilt left/right, tilt forward/back, and tap.
Each gesture is shown as a different LED colour and printed to Serial.

> **Note:** This is a basic threshold demo. For robust gesture recognition,
> use machine-learning models trained with [Edge Impulse](https://edgeimpulse.com).

### 3. `data_forwarder` — Edge Impulse Data Forwarder

Streams IMU data over Serial in the comma-separated format expected by the
[Edge Impulse CLI data forwarder](https://docs.edgeimpulse.com/docs/tools/edge-impulse-cli/cli-data-forwarder):

```
ax,ay,az,gx,gy,gz\r\n
```

- User button starts/stops recording
- LED: red = recording, green = idle
- Default sample rate: 100 Hz (configurable)

**Usage:**

```bash
npm install -g edge-impulse-cli
edge-impulse-data-forwarder --frequency 100
```

### 4. `ble_gesture` — BLE Gesture Input

Advertises as a BLE HID keyboard and maps IMU gestures to key presses:

| Gesture    | Key         |
|------------|-------------|
| Shake      | Space       |
| Tilt left  | Left arrow  |
| Tilt right | Right arrow |
| Tap        | Enter       |

LED: blue = advertising, green = connected.

Pair the board from your computer or phone's Bluetooth settings — it appears
as **"SenseCore Gesture"**.

---

### 5. `env_monitor` — Environmental Monitoring (TODO)

Reads BME280 (temperature, humidity, pressure) and VEML7700 (ambient light) over I2C
and prints to Serial at 1 Hz. Useful for environmental data logging and anomaly detection.

### 6. `audio_capture` — PDM Microphone Capture (TODO)

Captures audio from the on-board PDM microphone at 16 kHz and streams raw PCM
samples over Serial. Can be used with Edge Impulse for keyword detection or
sound classification.

### 7. `multi_sensor` — Multi-Sensor Data Forwarder (TODO)

Streams all sensor data (IMU + env + light + audio features) over Serial in
Edge Impulse data forwarder format. Enables multi-modal TinyML model training.

---

## Edge Impulse Integration

The `data_forwarder` and `multi_sensor` examples are starting points for building
ML-based gesture recognition, keyword detection, and environmental anomaly detection:

1. Collect training data with the data forwarder.
2. Train a model in the [Edge Impulse Studio](https://studio.edgeimpulse.com).
3. Export as an Arduino library and integrate into your sketch.

Resources:

- [Edge Impulse Documentation](https://docs.edgeimpulse.com)
- [Data Forwarder Guide](https://docs.edgeimpulse.com/docs/tools/edge-impulse-cli/cli-data-forwarder)
- [Deploying to Arduino](https://docs.edgeimpulse.com/docs/run-inference/arduino-library)
- [ESP32 Tutorials](https://docs.edgeimpulse.com/docs/edge-ai-hardware/mcu/espressif-esp32)

---

## License

These examples are provided as-is for the SenseCore development board.
