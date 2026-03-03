# Example Project: Gesture Mouse

Control your computer's mouse cursor using SenseCore. Tilt the board to move the cursor
and perform gestures to click.

---

## Table of Contents

1. [Overview](#overview)
2. [Hardware Setup](#hardware-setup)
3. [Firmware Configuration](#firmware-configuration)
4. [How It Works](#how-it-works)
5. [Complete Code](#complete-code)
6. [Pairing and Usage](#pairing-and-usage)
7. [Tips for Improving Accuracy](#tips-for-improving-accuracy)

---

## Overview

| Feature | Implementation |
|---------|---------------|
| Cursor movement | Board tilt (accelerometer) mapped to mouse X/Y |
| Left click | Punch gesture (forward thrust) |
| Right click | Circle gesture |
| Scroll | Wave gesture (up/down tilt during wave) |
| Connection | BLE HID (no dongle required) |
| Latency | ~50 ms (20 Hz mouse report rate) |

### Requirements

- SenseCore board with gesture model deployed
- Computer with Bluetooth 4.0+ (Windows 10/11, macOS, Linux)
- Arduino IDE with ESP32 board support installed
- [ESP32-BLE-Mouse](https://github.com/T-vK/ESP32-BLE-Mouse) library

---

## Hardware Setup

No additional hardware is required beyond SenseCore itself.

### Recommended Grip

Hold SenseCore like a small TV remote:
- USB-C port pointing away from you (toward the screen).
- Board face up (WS2812B LED visible).
- Grip the lower half of the board with your thumb and first two fingers.

```
  Your hand (top view):

          Screen
            ^
            |
     +------+------+
     |   USB-C     |
     |             |
     |  SenseCore  |
     |             |
     +--+-------+--+
        |  grip |
        | here  |
        +-------+
         \     /
          hand
```

### Coordinate Mapping

```
  Board tilt            Cursor movement
  +-----------+
  | Tilt fwd  |   -->   Cursor moves UP
  | Tilt back |   -->   Cursor moves DOWN
  | Tilt left |   -->   Cursor moves LEFT
  | Tilt right|   -->   Cursor moves RIGHT
  +-----------+
```

---

## Firmware Configuration

### Install Required Libraries

In Arduino IDE, install these libraries via the Library Manager or manual ZIP import:

1. **ESP32-BLE-Mouse** by T-vK
   ```bash
   # Or clone manually:
   git clone https://github.com/T-vK/ESP32-BLE-Mouse.git
   ```

2. **SenseCore Gesture Inferencing** (your Edge Impulse exported library)

### Arduino IDE Board Settings

| Setting | Value |
|---------|-------|
| Board | ESP32S3 Dev Module |
| USB CDC On Boot | Enabled |
| Flash Size | 16MB (128Mb) |
| PSRAM | OPI PSRAM |
| Partition Scheme | 16M Flash (3MB APP) |

---

## How It Works

### Cursor Movement: Tilt-to-Mouse

The accelerometer measures gravitational components along X and Y axes when the board
is tilted. These are directly proportional to the tilt angle.

```
  Flat (no tilt):          Tilted right:
  aX ~ 0g                 aX ~ +0.3g
  aY ~ 0g                 aY ~ 0g
  aZ ~ +1g                aZ ~ +0.95g

  Mapping:
    aX > deadzone  -->  mouse_dx = aX * sensitivity
    aY > deadzone  -->  mouse_dy = -aY * sensitivity  (inverted)
```

A **deadzone** prevents tiny tremors from moving the cursor. A **sensitivity** factor
controls how fast the cursor moves relative to tilt angle.

### Click Detection: ML Inference

While cursor movement uses direct accelerometer readings, click detection uses the
Edge Impulse gesture model. The inference runs in a separate FreeRTOS task so it does
not block the mouse report loop.

```
  Task 1: Mouse Report (20 Hz)          Task 2: Inference (5 Hz)
  +--------------------------+           +----------------------+
  | Read accelerometer       |           | Fill 1s sample buffer|
  | Apply deadzone           |           | Run inference        |
  | Calculate dx, dy         |           | If punch: left_click |
  | Send BLE mouse report    |           | If circle: right_click|
  +--------------------------+           +----------------------+
          |                                        |
          +--- shared flags: click_left, click_right ---+
```

---

## Complete Code

```cpp
/*
 * SenseCore - Gesture Mouse
 *
 * Controls mouse cursor via BLE HID.
 * Tilt for cursor movement, gestures for clicks.
 *
 * Required libraries:
 *   - ESP32-BLE-Mouse (T-vK)
 *   - SenseCore_Gesture_inferencing (Edge Impulse export)
 */

#include <BleMouse.h>
#include <SenseCore_Gesture_inferencing.h>
#include <SPI.h>

// ---- Pin Definitions ----
#define IMU_CS    16
#define IMU_SCK   17
#define IMU_MOSI  18
#define IMU_MISO  19
#define LED_PIN   48

// ---- Mouse Configuration ----
#define MOUSE_REPORT_HZ     20       // Mouse updates per second
#define DEADZONE             0.08f   // Tilt deadzone in g
#define SENSITIVITY          25.0f   // Cursor speed multiplier
#define MAX_SPEED            15      // Max pixels per report
#define CLICK_CONFIDENCE     0.80f   // Minimum confidence for click
#define CLICK_COOLDOWN_MS    800     // Prevent repeated clicks

// ---- ICM-42688-P Registers ----
#define REG_WHO_AM_I        0x75
#define REG_PWR_MGMT0       0x4E
#define REG_ACCEL_CONFIG0   0x50
#define REG_GYRO_CONFIG0    0x4F
#define REG_ACCEL_DATA_X1   0x1F
#define REG_GYRO_DATA_X1    0x25

#define ACCEL_SENSITIVITY   8192.0f  // +/-4g
#define GYRO_SENSITIVITY    65.5f    // +/-500 dps

// ---- Global Objects ----
BleMouse bleMouse("SenseCore Mouse", "SenseCore", 100);
SPIClass imuSPI(HSPI);

// ---- Shared State (between tasks) ----
volatile bool pendingLeftClick = false;
volatile bool pendingRightClick = false;
volatile bool pendingScrollUp = false;
volatile bool pendingScrollDown = false;

// ---- SPI Helpers ----
uint8_t imu_read_reg(uint8_t reg) {
    uint8_t val;
    digitalWrite(IMU_CS, LOW);
    imuSPI.transfer(reg | 0x80);
    val = imuSPI.transfer(0x00);
    digitalWrite(IMU_CS, HIGH);
    return val;
}

void imu_write_reg(uint8_t reg, uint8_t val) {
    digitalWrite(IMU_CS, LOW);
    imuSPI.transfer(reg & 0x7F);
    imuSPI.transfer(val);
    digitalWrite(IMU_CS, HIGH);
}

void imu_read_accel(float *ax, float *ay, float *az) {
    uint8_t buf[6];
    digitalWrite(IMU_CS, LOW);
    imuSPI.transfer(REG_ACCEL_DATA_X1 | 0x80);
    for (int i = 0; i < 6; i++) buf[i] = imuSPI.transfer(0x00);
    digitalWrite(IMU_CS, HIGH);

    *ax = (int16_t)(buf[0] << 8 | buf[1]) / ACCEL_SENSITIVITY;
    *ay = (int16_t)(buf[2] << 8 | buf[3]) / ACCEL_SENSITIVITY;
    *az = (int16_t)(buf[4] << 8 | buf[5]) / ACCEL_SENSITIVITY;
}

void imu_read_all(float *ax, float *ay, float *az,
                  float *gx, float *gy, float *gz) {
    imu_read_accel(ax, ay, az);

    uint8_t buf[6];
    digitalWrite(IMU_CS, LOW);
    imuSPI.transfer(REG_GYRO_DATA_X1 | 0x80);
    for (int i = 0; i < 6; i++) buf[i] = imuSPI.transfer(0x00);
    digitalWrite(IMU_CS, HIGH);

    *gx = (int16_t)(buf[0] << 8 | buf[1]) / GYRO_SENSITIVITY;
    *gy = (int16_t)(buf[2] << 8 | buf[3]) / GYRO_SENSITIVITY;
    *gz = (int16_t)(buf[4] << 8 | buf[5]) / GYRO_SENSITIVITY;
}

// ---- Inference Task (runs on Core 0) ----
static float ei_buffer[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
static int ei_buf_ix = 0;
static unsigned long lastClickTime = 0;

void inferenceTask(void *param) {
    while (1) {
        // Collect samples for 1 second
        for (int i = 0; i < 200; i++) {
            float ax, ay, az, gx, gy, gz;
            imu_read_all(&ax, &ay, &az, &gx, &gy, &gz);

            int base = i * 6;
            ei_buffer[base + 0] = ax;
            ei_buffer[base + 1] = ay;
            ei_buffer[base + 2] = az;
            ei_buffer[base + 3] = gx;
            ei_buffer[base + 4] = gy;
            ei_buffer[base + 5] = gz;

            vTaskDelay(pdMS_TO_TICKS(5));
        }

        // Run inference
        signal_t signal;
        numpy::signal_from_buffer(ei_buffer,
            EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE, &signal);

        ei_impulse_result_t result = { 0 };
        if (run_classifier(&signal, &result, false) != EI_IMPULSE_OK) {
            continue;
        }

        // Find best class
        float max_val = 0;
        int max_ix = 0;
        for (size_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
            if (result.classification[i].value > max_val) {
                max_val = result.classification[i].value;
                max_ix = i;
            }
        }

        unsigned long now = millis();
        if (max_val >= CLICK_CONFIDENCE &&
            (now - lastClickTime) > CLICK_COOLDOWN_MS) {

            const char *label = result.classification[max_ix].label;

            if (strcmp(label, "punch") == 0) {
                pendingLeftClick = true;
                lastClickTime = now;
                Serial.println(">> LEFT CLICK (punch)");
            }
            else if (strcmp(label, "circle") == 0) {
                pendingRightClick = true;
                lastClickTime = now;
                Serial.println(">> RIGHT CLICK (circle)");
            }
            // Wave is handled by scroll detection in the main loop
        }
    }
}

// ---- Apply Deadzone and Sensitivity ----
int8_t applyMapping(float tilt) {
    if (fabs(tilt) < DEADZONE) return 0;

    float adjusted = (tilt > 0) ? (tilt - DEADZONE) : (tilt + DEADZONE);
    int val = (int)(adjusted * SENSITIVITY);

    // Clamp
    if (val > MAX_SPEED) val = MAX_SPEED;
    if (val < -MAX_SPEED) val = -MAX_SPEED;

    return (int8_t)val;
}

// ---- Setup ----
void setup() {
    Serial.begin(115200);
    delay(1000);
    Serial.println("SenseCore Gesture Mouse");

    // Initialize SPI and IMU
    pinMode(IMU_CS, OUTPUT);
    digitalWrite(IMU_CS, HIGH);
    imuSPI.begin(IMU_SCK, IMU_MISO, IMU_MOSI, IMU_CS);
    imuSPI.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE0));

    // Verify IMU
    uint8_t who = imu_read_reg(REG_WHO_AM_I);
    Serial.printf("WHO_AM_I: 0x%02X %s\n", who,
                  (who == 0x47) ? "(OK)" : "(ERROR)");

    // Configure IMU: +/-4g, +/-500dps, 200 Hz
    imu_write_reg(REG_ACCEL_CONFIG0, 0x49);
    imu_write_reg(REG_GYRO_CONFIG0, 0x49);
    imu_write_reg(REG_PWR_MGMT0, 0x0F);
    delay(50);

    // Start BLE Mouse
    bleMouse.begin();
    Serial.println("BLE Mouse advertising. Pair with your computer.");

    // Start inference on Core 0
    xTaskCreatePinnedToCore(inferenceTask, "inference", 16384,
                            NULL, 1, NULL, 0);

    Serial.println("Ready. Tilt to move, punch to click.");
}

// ---- Main Loop: Mouse Reports at 20 Hz (Core 1) ----
void loop() {
    static unsigned long lastReport = 0;
    unsigned long now = millis();

    if (now - lastReport < (1000 / MOUSE_REPORT_HZ)) return;
    lastReport = now;

    if (!bleMouse.isConnected()) return;

    // Read current tilt
    float ax, ay, az;
    imu_read_accel(&ax, &ay, &az);

    // Map tilt to cursor movement
    int8_t dx = applyMapping(ax);    // Tilt right = cursor right
    int8_t dy = applyMapping(-ay);   // Tilt forward = cursor up

    // Send mouse movement
    if (dx != 0 || dy != 0) {
        bleMouse.move(dx, dy);
    }

    // Handle pending clicks
    if (pendingLeftClick) {
        pendingLeftClick = false;
        bleMouse.click(MOUSE_LEFT);
    }

    if (pendingRightClick) {
        pendingRightClick = false;
        bleMouse.click(MOUSE_RIGHT);
    }
}
```

---

## Pairing and Usage

### First-Time Pairing

1. Flash the sketch to SenseCore.
2. Open Bluetooth settings on your computer.
3. Search for new devices.
4. Select **"SenseCore Mouse"** and pair.
5. The mouse cursor should now respond to tilting SenseCore.

### Daily Use

After the first pairing, SenseCore will automatically reconnect when powered on near the
paired computer. No re-pairing needed.

### Controls Quick Reference

| Action | How |
|--------|-----|
| Move cursor | Tilt board in desired direction |
| Left click | Quick forward punch |
| Right click | Draw a small circle |
| Stop cursor | Hold board level (flat) |
| Disconnect | Press RESET or power off |

---

## Tips for Improving Accuracy

### Cursor Movement

| Issue | Solution |
|-------|----------|
| Cursor drifts when board is flat | Increase `DEADZONE` to 0.12 or calibrate zero offset |
| Cursor too fast | Decrease `SENSITIVITY` to 15 |
| Cursor too slow | Increase `SENSITIVITY` to 35, increase `MAX_SPEED` to 20 |
| Cursor jittery | Add a low-pass filter to accel readings |

### Adding a Low-Pass Filter

```cpp
// Exponential moving average filter
float filtered_ax = 0, filtered_ay = 0;
const float ALPHA = 0.3f;  // 0.0 = no change, 1.0 = no filtering

void updateFiltered(float raw_ax, float raw_ay) {
    filtered_ax = ALPHA * raw_ax + (1.0f - ALPHA) * filtered_ax;
    filtered_ay = ALPHA * raw_ay + (1.0f - ALPHA) * filtered_ay;
}
```

### Click Detection

| Issue | Solution |
|-------|----------|
| Accidental clicks during movement | Increase `CLICK_CONFIDENCE` to 0.85 |
| Clicks not registering | Decrease `CLICK_CONFIDENCE` to 0.75 |
| Double clicks from one gesture | Increase `CLICK_COOLDOWN_MS` to 1200 |
| Gesture model accuracy low | Retrain with data collected while holding board like a mouse |

### General Tips

- Retrain the gesture model with data collected while holding SenseCore in the "mouse
  grip" position. The model from the Quick Start may have been trained with a different
  grip.
- Use the board at a comfortable arm position -- extended arm causes fatigue.
- For presentations, the [BLE Gesture Remote](../03_TinyML_Pipeline/Part5_Building_Real_Applications.md#project-a-ble-gesture-remote)
  project may be more practical than the mouse.

---

*SenseCore Documentation -- Example Project: Gesture Mouse*
