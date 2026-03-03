# Example Project: Fitness Tracker

Build a wrist-worn fitness tracker with SenseCore that counts steps, classifies
activities, and logs data to a web dashboard over WiFi.

---

## Table of Contents

1. [Overview](#overview)
2. [Hardware Setup](#hardware-setup)
3. [Step Counter: Peak Detection Algorithm](#step-counter-peak-detection-algorithm)
4. [Activity Classifier: Sit, Walk, Run](#activity-classifier-sit-walk-run)
5. [WiFi Data Logging](#wifi-data-logging)
6. [Complete Code](#complete-code)
7. [Web Dashboard](#web-dashboard)
8. [Extending with Heart Rate Sensor via Qwiic](#extending-with-heart-rate-sensor-via-qwiic)

---

## Overview

| Feature | Implementation |
|---------|---------------|
| Step counting | Accelerometer peak detection algorithm |
| Activity classification | Edge Impulse model (sit/walk/run) |
| Data logging | WiFi HTTP POST to a local server |
| Visual feedback | WS2812B LED color indicates activity |
| Heart rate (optional) | MAX30102 via Qwiic connector |
| Battery life | ~6 hours with WiFi logging every 30s |

---

## Hardware Setup

### Wrist Mount

Attach SenseCore to your wrist using one of these methods:

1. **Watch strap mount:** Print the STL bracket from the
   [Design Files](../07_Design_Files.md) and attach to a standard 20 mm watch strap.
2. **Wristband:** Use a wide elastic wristband with a pocket.
3. **Temporary:** Rubber band or tape for prototyping.

```
  Wrist Mount Orientation:

  +--- Board faces up ---+
  |                      |
  | USB-C toward fingers |
  |                      |
  +------- wrist --------+

  This orientation means:
    X axis: across the wrist (lateral)
    Y axis: along the forearm (toward fingers)
    Z axis: up from the wrist (vertical when arm hangs down)
```

### Orientation Matters

The step counter and activity classifier are sensitive to board orientation. Always
wear SenseCore in the same orientation during use as during training data collection.

---

## Step Counter: Peak Detection Algorithm

Step counting does not require machine learning. A well-tuned peak detection algorithm
on the accelerometer signal is simpler, more power-efficient, and very accurate.

### How It Works

Each footstep produces a characteristic acceleration peak. The algorithm:

1. Compute the **magnitude** of the acceleration vector: `mag = sqrt(ax^2 + ay^2 + az^2)`
2. Apply a **bandpass filter** (0.5 Hz - 5 Hz) to isolate walking/running cadence.
3. Detect **peaks** above a threshold.
4. Apply **debounce** (minimum 250 ms between steps) to reject false peaks.

```
  Acceleration Magnitude During Walking:

  Magnitude (g)
  2.0 |         *              *              *
      |       *   *          *   *          *   *
  1.5 |     *       *      *       *      *       *
      |   *           *  *           *  *           *
  1.0 | *               *               *
      |
  0.5 +-------------------------------------------------> time
          step 1        step 2        step 3

  Threshold line at 1.2g -- peaks above this are counted as steps.
```

### Step Detection Code

```cpp
// Step counter configuration
#define STEP_THRESHOLD      1.2f    // Acceleration magnitude threshold (g)
#define STEP_DEBOUNCE_MS    250     // Minimum time between steps
#define STEP_FILTER_ALPHA   0.1f    // Low-pass filter coefficient

static uint32_t stepCount = 0;
static unsigned long lastStepTime = 0;
static float filteredMag = 1.0f;
static bool aboveThreshold = false;

void updateStepCounter(float ax, float ay, float az) {
    // Compute acceleration magnitude
    float mag = sqrtf(ax * ax + ay * ay + az * az);

    // Low-pass filter to smooth noise
    filteredMag = STEP_FILTER_ALPHA * mag +
                  (1.0f - STEP_FILTER_ALPHA) * filteredMag;

    // Peak detection with debounce
    unsigned long now = millis();

    if (filteredMag > STEP_THRESHOLD && !aboveThreshold) {
        aboveThreshold = true;

        if ((now - lastStepTime) > STEP_DEBOUNCE_MS) {
            stepCount++;
            lastStepTime = now;
        }
    }
    else if (filteredMag < (STEP_THRESHOLD - 0.1f)) {
        // Hysteresis: require signal to drop below (threshold - 0.1g)
        aboveThreshold = false;
    }
}

uint32_t getStepCount() {
    return stepCount;
}

void resetStepCount() {
    stepCount = 0;
}
```

### Tuning the Step Counter

| Parameter | Walking | Running | Notes |
|-----------|---------|---------|-------|
| `STEP_THRESHOLD` | 1.1 - 1.3 g | 1.5 - 2.0 g | Higher for running |
| `STEP_DEBOUNCE_MS` | 300 ms | 200 ms | Running has faster cadence |
| `STEP_FILTER_ALPHA` | 0.1 | 0.15 | Less smoothing for fast impacts |

For a tracker that handles both walking and running, use `STEP_THRESHOLD = 1.2` and
`STEP_DEBOUNCE_MS = 250` as a good compromise.

---

## Activity Classifier: Sit, Walk, Run

### Training a Fitness Model

Follow the TinyML Pipeline (Parts 2-4) to train a model with these classes:

| Class | Recording Method | Duration |
|-------|-----------------|----------|
| `sitting` | Sit at desk, SenseCore on wrist, normal movements | 3 min |
| `walking` | Walk at a normal pace indoors | 3 min |
| `running` | Jog at moderate pace | 3 min |

### Model Configuration

| Setting | Value |
|---------|-------|
| Window size | 2000 ms |
| Window shift | 1000 ms |
| ODR | 100 Hz (sufficient for body motion) |
| Processing | Spectral Analysis |
| Learning | 2x Dense(20) |
| Epochs | 40 |

### Activity Smoothing

Raw inference can flicker between classes. Use a **majority vote** over recent
predictions to stabilize the output:

```cpp
#define SMOOTHING_WINDOW  5

static int recentPredictions[SMOOTHING_WINDOW] = {0};
static int predIndex = 0;

int getSmoothedActivity(int rawPrediction) {
    recentPredictions[predIndex++ % SMOOTHING_WINDOW] = rawPrediction;

    // Count occurrences of each class
    int counts[3] = {0, 0, 0};  // sitting, walking, running
    for (int i = 0; i < SMOOTHING_WINDOW; i++) {
        counts[recentPredictions[i]]++;
    }

    // Return the most frequent class
    int maxCount = 0, maxClass = 0;
    for (int i = 0; i < 3; i++) {
        if (counts[i] > maxCount) {
            maxCount = counts[i];
            maxClass = i;
        }
    }
    return maxClass;
}
```

---

## WiFi Data Logging

### Server Setup

Set up a simple HTTP server to receive fitness data. Here is a minimal Node.js example:

```javascript
// server.js -- Fitness data receiver
const express = require('express');
const fs = require('fs');
const app = express();

app.use(express.json());

let dataLog = [];

app.post('/api/fitness', (req, res) => {
    const entry = {
        ...req.body,
        server_time: new Date().toISOString()
    };
    dataLog.push(entry);
    console.log(`[${entry.server_time}] Steps: ${entry.steps}, ` +
                `Activity: ${entry.activity}`);
    res.json({ status: 'ok' });
});

app.get('/api/fitness', (req, res) => {
    res.json(dataLog);
});

app.get('/dashboard', (req, res) => {
    res.sendFile(__dirname + '/dashboard.html');
});

app.listen(3000, () => {
    console.log('Fitness server running on http://localhost:3000');
});
```

Run the server:

```bash
npm install express
node server.js
```

### Sending Data from SenseCore

```cpp
#include <WiFi.h>
#include <HTTPClient.h>

const char *WIFI_SSID = "your-network";
const char *WIFI_PASS = "your-password";
const char *SERVER_URL = "http://192.168.1.100:3000/api/fitness";

void sendFitnessData(uint32_t steps, const char *activity,
                     float confidence) {
    if (WiFi.status() != WL_CONNECTED) return;

    HTTPClient http;
    http.begin(SERVER_URL);
    http.addHeader("Content-Type", "application/json");

    char json[256];
    snprintf(json, sizeof(json),
        "{"
        "\"device\":\"sensecore-01\","
        "\"steps\":%lu,"
        "\"activity\":\"%s\","
        "\"confidence\":%.2f,"
        "\"uptime\":%lu"
        "}",
        steps, activity, confidence, millis() / 1000);

    int httpCode = http.POST(json);
    if (httpCode == 200) {
        Serial.println("Data sent successfully");
    } else {
        Serial.printf("HTTP error: %d\n", httpCode);
    }
    http.end();
}
```

---

## Complete Code

```cpp
/*
 * SenseCore - Fitness Tracker
 *
 * Features:
 *   - Step counting (accelerometer peak detection)
 *   - Activity classification (sit/walk/run via Edge Impulse)
 *   - WiFi data logging to HTTP server
 *   - LED status indication
 *
 * Board: ESP32S3 Dev Module
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include <SenseCore_Fitness_inferencing.h>
#include <SPI.h>
#include <math.h>

// ---- Configuration ----
const char *WIFI_SSID   = "your-network";
const char *WIFI_PASS   = "your-password";
const char *SERVER_URL  = "http://192.168.1.100:3000/api/fitness";
#define LOG_INTERVAL_MS  30000  // Send data every 30 seconds

// ---- Pin Definitions ----
#define IMU_CS    16
#define IMU_SCK   17
#define IMU_MOSI  18
#define IMU_MISO  19
#define LED_PIN   48

// ---- IMU Registers ----
#define REG_ACCEL_DATA_X1   0x1F
#define REG_GYRO_DATA_X1    0x25
#define REG_PWR_MGMT0       0x4E
#define REG_ACCEL_CONFIG0   0x50
#define REG_GYRO_CONFIG0    0x4F
#define REG_WHO_AM_I        0x75

#define ACCEL_SENSITIVITY   8192.0f
#define GYRO_SENSITIVITY    65.5f

// ---- Step Counter ----
#define STEP_THRESHOLD      1.2f
#define STEP_DEBOUNCE_MS    250
#define STEP_FILTER_ALPHA   0.1f

static uint32_t stepCount = 0;
static unsigned long lastStepTime = 0;
static float filteredMag = 1.0f;
static bool aboveThreshold = false;

// ---- Activity Classifier ----
#define SMOOTHING_WINDOW    5
static int recentActivities[SMOOTHING_WINDOW] = {0};
static int activityIndex = 0;
static const char *activityNames[] = {"sitting", "walking", "running"};
static const uint8_t activityColors[][3] = {
    {0, 0, 128},    // sitting: dim blue
    {0, 255, 0},    // walking: green
    {255, 128, 0},  // running: orange
};
static int currentActivity = 0;
static float currentConfidence = 0;

// ---- WiFi Logging ----
static unsigned long lastLogTime = 0;

// ---- SPI / IMU ----
SPIClass imuSPI(HSPI);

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

void imu_read_all(float *ax, float *ay, float *az,
                  float *gx, float *gy, float *gz) {
    uint8_t buf[6];
    digitalWrite(IMU_CS, LOW);
    imuSPI.transfer(REG_ACCEL_DATA_X1 | 0x80);
    for (int i = 0; i < 6; i++) buf[i] = imuSPI.transfer(0x00);
    digitalWrite(IMU_CS, HIGH);

    *ax = (int16_t)(buf[0] << 8 | buf[1]) / ACCEL_SENSITIVITY;
    *ay = (int16_t)(buf[2] << 8 | buf[3]) / ACCEL_SENSITIVITY;
    *az = (int16_t)(buf[4] << 8 | buf[5]) / ACCEL_SENSITIVITY;

    uint8_t gbuf[6];
    digitalWrite(IMU_CS, LOW);
    imuSPI.transfer(REG_GYRO_DATA_X1 | 0x80);
    for (int i = 0; i < 6; i++) gbuf[i] = imuSPI.transfer(0x00);
    digitalWrite(IMU_CS, HIGH);

    *gx = (int16_t)(gbuf[0] << 8 | gbuf[1]) / GYRO_SENSITIVITY;
    *gy = (int16_t)(gbuf[2] << 8 | gbuf[3]) / GYRO_SENSITIVITY;
    *gz = (int16_t)(gbuf[4] << 8 | gbuf[5]) / GYRO_SENSITIVITY;
}

// ---- Step Counter ----
void updateStepCounter(float ax, float ay, float az) {
    float mag = sqrtf(ax * ax + ay * ay + az * az);
    filteredMag = STEP_FILTER_ALPHA * mag +
                  (1.0f - STEP_FILTER_ALPHA) * filteredMag;

    unsigned long now = millis();
    if (filteredMag > STEP_THRESHOLD && !aboveThreshold) {
        aboveThreshold = true;
        if ((now - lastStepTime) > STEP_DEBOUNCE_MS) {
            stepCount++;
            lastStepTime = now;
        }
    } else if (filteredMag < (STEP_THRESHOLD - 0.1f)) {
        aboveThreshold = false;
    }
}

// ---- Activity Smoothing ----
int getSmoothedActivity(int raw) {
    recentActivities[activityIndex++ % SMOOTHING_WINDOW] = raw;
    int counts[3] = {0};
    for (int i = 0; i < SMOOTHING_WINDOW; i++) {
        counts[recentActivities[i]]++;
    }
    int best = 0;
    for (int i = 1; i < 3; i++) {
        if (counts[i] > counts[best]) best = i;
    }
    return best;
}

// ---- WS2812B (simplified, using RMT) ----
#include "driver/rmt.h"
// (In production, use the ws2812 driver from the firmware.
//  This is a simplified placeholder for the example.)

void setLED(uint8_t r, uint8_t g, uint8_t b) {
    // Placeholder -- use ws2812_set_color(r, g, b) from the SenseCore driver
    neopixelWrite(LED_PIN, r, g, b);
}

// ---- WiFi Data Logging ----
void sendFitnessData() {
    if (WiFi.status() != WL_CONNECTED) return;

    HTTPClient http;
    http.begin(SERVER_URL);
    http.addHeader("Content-Type", "application/json");

    char json[256];
    snprintf(json, sizeof(json),
        "{\"device\":\"sensecore-01\",\"steps\":%lu,"
        "\"activity\":\"%s\",\"confidence\":%.2f,"
        "\"uptime\":%lu}",
        stepCount, activityNames[currentActivity],
        currentConfidence, millis() / 1000);

    int code = http.POST(json);
    if (code > 0) {
        Serial.printf("Logged: steps=%lu, activity=%s (HTTP %d)\n",
                      stepCount, activityNames[currentActivity], code);
    }
    http.end();
}

// ---- Inference Task ----
static float ei_buffer[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];

void inferenceTask(void *param) {
    while (1) {
        // Collect 2 seconds of data at 100 Hz
        int samplesNeeded = EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE / 6;
        for (int i = 0; i < samplesNeeded; i++) {
            float ax, ay, az, gx, gy, gz;
            imu_read_all(&ax, &ay, &az, &gx, &gy, &gz);

            int base = i * 6;
            ei_buffer[base + 0] = ax;
            ei_buffer[base + 1] = ay;
            ei_buffer[base + 2] = az;
            ei_buffer[base + 3] = gx;
            ei_buffer[base + 4] = gy;
            ei_buffer[base + 5] = gz;

            // Also update step counter
            updateStepCounter(ax, ay, az);

            vTaskDelay(pdMS_TO_TICKS(10));  // 100 Hz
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
        float maxVal = 0;
        int maxIx = 0;
        for (size_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
            if (result.classification[i].value > maxVal) {
                maxVal = result.classification[i].value;
                maxIx = i;
            }
        }

        int smoothed = getSmoothedActivity(maxIx);
        if (smoothed != currentActivity) {
            currentActivity = smoothed;
            setLED(activityColors[smoothed][0],
                   activityColors[smoothed][1],
                   activityColors[smoothed][2]);
            Serial.printf("Activity changed: %s\n",
                         activityNames[smoothed]);
        }
        currentConfidence = maxVal;
    }
}

// ---- Setup ----
void setup() {
    Serial.begin(115200);
    delay(500);
    Serial.println("SenseCore Fitness Tracker");

    // Initialize SPI and IMU
    pinMode(IMU_CS, OUTPUT);
    digitalWrite(IMU_CS, HIGH);
    imuSPI.begin(IMU_SCK, IMU_MISO, IMU_MOSI, IMU_CS);
    imuSPI.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE0));

    imu_write_reg(REG_ACCEL_CONFIG0, 0x48);  // +/-4g, 100 Hz
    imu_write_reg(REG_GYRO_CONFIG0, 0x48);   // +/-500 dps, 100 Hz
    imu_write_reg(REG_PWR_MGMT0, 0x0F);
    delay(50);

    Serial.printf("IMU WHO_AM_I: 0x%02X\n", imu_read_reg(REG_WHO_AM_I));

    // Initialize LED
    pinMode(LED_PIN, OUTPUT);
    setLED(0, 0, 128);  // Blue = starting

    // Connect WiFi
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    Serial.print("Connecting to WiFi");
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    Serial.printf("\nWiFi connected: %s\n",
                  WiFi.localIP().toString().c_str());

    // Start inference task on Core 0
    xTaskCreatePinnedToCore(inferenceTask, "inference", 16384,
                            NULL, 1, NULL, 0);

    Serial.println("Fitness Tracker ready. Start moving!");
}

// ---- Main Loop: Logging + Display ----
void loop() {
    unsigned long now = millis();

    // Periodic WiFi logging
    if (now - lastLogTime > LOG_INTERVAL_MS) {
        sendFitnessData();
        lastLogTime = now;
    }

    // Periodic serial status
    static unsigned long lastPrint = 0;
    if (now - lastPrint > 5000) {
        Serial.printf("Steps: %lu | Activity: %s (%.0f%%) | "
                      "Uptime: %lus\n",
                      stepCount, activityNames[currentActivity],
                      currentConfidence * 100, now / 1000);
        lastPrint = now;
    }

    delay(100);
}
```

---

## Web Dashboard

Create a simple HTML dashboard to visualize the fitness data:

```html
<!-- dashboard.html -->
<!DOCTYPE html>
<html>
<head>
    <title>SenseCore Fitness Dashboard</title>
    <style>
        body { font-family: Arial, sans-serif; max-width: 800px; margin: auto; padding: 20px; }
        .stat { display: inline-block; padding: 20px; margin: 10px; border-radius: 10px;
                background: #f0f0f0; text-align: center; min-width: 150px; }
        .stat h2 { margin: 0; font-size: 2.5em; }
        .stat p { margin: 5px 0 0 0; color: #666; }
        #log { max-height: 400px; overflow-y: auto; font-family: monospace; font-size: 0.9em; }
    </style>
</head>
<body>
    <h1>SenseCore Fitness Dashboard</h1>
    <div>
        <div class="stat"><h2 id="steps">0</h2><p>Steps</p></div>
        <div class="stat"><h2 id="activity">--</h2><p>Activity</p></div>
        <div class="stat"><h2 id="confidence">--%</h2><p>Confidence</p></div>
    </div>
    <h3>Activity Log</h3>
    <div id="log"></div>
    <script>
        async function refresh() {
            const res = await fetch('/api/fitness');
            const data = await res.json();
            if (data.length > 0) {
                const latest = data[data.length - 1];
                document.getElementById('steps').textContent = latest.steps;
                document.getElementById('activity').textContent = latest.activity;
                document.getElementById('confidence').textContent =
                    Math.round(latest.confidence * 100) + '%';
            }
            const log = data.slice(-20).reverse().map(d =>
                `${d.server_time} | Steps: ${d.steps} | ${d.activity}`
            ).join('\n');
            document.getElementById('log').textContent = log;
        }
        setInterval(refresh, 5000);
        refresh();
    </script>
</body>
</html>
```

---

## Extending with Heart Rate Sensor via Qwiic

Connect a MAX30102 heart rate / SpO2 sensor to the Qwiic port for a more complete
fitness tracker.

### Wiring

No wiring needed -- just plug a Qwiic cable between SenseCore and the MAX30102 breakout.

### Code Addition

```cpp
#include <Wire.h>
#include <MAX30105.h>
#include <heartRate.h>

MAX30105 heartSensor;
const byte RATE_SIZE = 4;
byte rates[RATE_SIZE];
byte rateSpot = 0;
float beatsPerMinute = 0;
int beatAvg = 0;

void setupHeartRate() {
    Wire.begin(20, 21);  // SDA=GPIO20, SCL=GPIO21
    if (!heartSensor.begin(Wire, I2C_SPEED_FAST)) {
        Serial.println("MAX30102 not found!");
        return;
    }
    heartSensor.setup();
    heartSensor.setPulseAmplitudeRed(0x0A);  // Low for proximity
}

void updateHeartRate() {
    long irValue = heartSensor.getIR();
    if (checkForBeat(irValue)) {
        long delta = millis() - lastBeat;
        lastBeat = millis();
        beatsPerMinute = 60.0 / (delta / 1000.0);

        if (beatsPerMinute > 20 && beatsPerMinute < 255) {
            rates[rateSpot++ % RATE_SIZE] = (byte)beatsPerMinute;
            beatAvg = 0;
            for (byte i = 0; i < RATE_SIZE; i++) beatAvg += rates[i];
            beatAvg /= RATE_SIZE;
        }
    }
}
```

Then include `"bpm": beatAvg` in the JSON payload sent to the server.

See [Expanding with Qwiic](../06_Expanding_with_Qwiic.md) for more sensor options.

---

*SenseCore Documentation -- Example Project: Fitness Tracker*
