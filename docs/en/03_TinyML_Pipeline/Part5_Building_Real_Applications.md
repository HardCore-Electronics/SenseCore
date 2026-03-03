# Part 5: Building Real Applications

You have trained and deployed a gesture classifier to SenseCore. Now it is time to build
complete applications that do something useful with those classifications. This guide
presents three progressively advanced projects.

---

## Table of Contents

1. [Project A: BLE Gesture Remote](#project-a-ble-gesture-remote)
2. [Project B: Fitness Activity Classifier](#project-b-fitness-activity-classifier)
3. [Project C: Industrial Vibration Monitor](#project-c-industrial-vibration-monitor)
4. [Ideas for Further Projects](#ideas-for-further-projects)

---

## Project A: BLE Gesture Remote

### Overview

Turn SenseCore into a wireless gesture-based remote control. Wave to advance a
presentation slide, circle to go back, and punch to toggle play/pause in a media player.

### How It Works

```
  SenseCore                 BLE                    Computer
  +----------+         (BLE HID)              +-------------+
  | IMU data |  ---->  Gesture    ---->  BLE   | Keyboard    |
  | Inference|  ---->  to HID    ---->  HID    | emulation   |
  |          |         mapping         Profile | Right Arrow |
  +----------+                                 | Left Arrow  |
                                               | Space       |
                                               +-------------+
```

SenseCore advertises as a **BLE HID keyboard**. When a gesture is recognized with
sufficient confidence, it sends the corresponding keypress over BLE.

### Gesture-to-Key Mapping

| Gesture | Key Sent | Use Case |
|---------|----------|----------|
| Wave (right) | Right Arrow | Next slide / Next track |
| Circle | Left Arrow | Previous slide / Previous track |
| Punch | Space | Play/Pause / Start/Stop |
| Idle | (nothing) | No action |

### Code Walkthrough

```cpp
/*
 * SenseCore - BLE Gesture Remote
 *
 * Emulates a BLE HID keyboard. Gestures are mapped to keystrokes.
 * Compatible with Windows, macOS, Linux, iOS, Android.
 *
 * Based on ESP32-BLE-Keyboard library.
 * Install: https://github.com/T-vK/ESP32-BLE-Keyboard
 */

#include <BleKeyboard.h>
#include <SenseCore_Gesture_inferencing.h>
#include "icm42688.h"

BleKeyboard bleKeyboard("SenseCore Remote", "SenseCore", 100);

// Inference buffer
static float buffer[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
static int buf_ix = 0;

// Debounce: prevent repeated triggers
static unsigned long lastGestureTime = 0;
static const unsigned long DEBOUNCE_MS = 1000;

void setup() {
    Serial.begin(115200);
    Serial.println("SenseCore BLE Gesture Remote");

    // Initialize IMU
    icm42688_init();

    // Start BLE keyboard
    bleKeyboard.begin();
    Serial.println("BLE advertising started. Pair with your computer.");
}

void handleGesture(const char *label, float confidence) {
    unsigned long now = millis();
    if (now - lastGestureTime < DEBOUNCE_MS) return;  // Debounce
    if (confidence < 0.80f) return;  // Higher threshold for remote

    if (!bleKeyboard.isConnected()) {
        Serial.println("BLE not connected");
        return;
    }

    if (strcmp(label, "wave") == 0) {
        Serial.println(">> Sending: Right Arrow");
        bleKeyboard.write(KEY_RIGHT_ARROW);
        lastGestureTime = now;
    }
    else if (strcmp(label, "circle") == 0) {
        Serial.println(">> Sending: Left Arrow");
        bleKeyboard.write(KEY_LEFT_ARROW);
        lastGestureTime = now;
    }
    else if (strcmp(label, "punch") == 0) {
        Serial.println(">> Sending: Space");
        bleKeyboard.write(' ');
        lastGestureTime = now;
    }
    // "idle" -- do nothing
}

void loop() {
    // Read IMU sample
    float ax, ay, az, gx, gy, gz;
    icm42688_read_scaled(&ax, &ay, &az, &gx, &gy, &gz);

    buffer[buf_ix++] = ax;
    buffer[buf_ix++] = ay;
    buffer[buf_ix++] = az;
    buffer[buf_ix++] = gx;
    buffer[buf_ix++] = gy;
    buffer[buf_ix++] = gz;

    if (buf_ix >= EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE) {
        buf_ix = 0;

        // Run inference
        signal_t signal;
        numpy::signal_from_buffer(buffer,
            EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE, &signal);

        ei_impulse_result_t result = { 0 };
        run_classifier(&signal, &result, false);

        // Find best prediction
        float max_val = 0;
        const char *max_label = "";
        for (size_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
            if (result.classification[i].value > max_val) {
                max_val = result.classification[i].value;
                max_label = result.classification[i].label;
            }
        }

        handleGesture(max_label, max_val);
    }

    delayMicroseconds(5000);  // 200 Hz
}
```

### Pairing with Your Computer

1. Flash the sketch to SenseCore.
2. On your computer, open Bluetooth settings.
3. Look for **"SenseCore Remote"** and pair.
4. Open a presentation (PowerPoint, Google Slides, Keynote).
5. Perform gestures to control slides.

### Tips for Reliable Operation

- Use a confidence threshold of **0.80** or higher for remotes (false positives are
  annoying during a presentation).
- The 1-second debounce prevents double triggers from a single gesture.
- Keep SenseCore within 10 meters of the computer for reliable BLE connection.
- Battery life with BLE active: approximately 5 hours with a 400 mAh LiPo.

---

## Project B: Fitness Activity Classifier

### Overview

Build a wearable activity classifier that recognizes sitting, walking, running, and
cycling. Display the current activity on the LED and serial monitor, and optionally
log data over WiFi.

### Step 1: Collect New Training Data

You need a new model trained on fitness activities, not hand gestures.

| Class | How to Record | Duration | Notes |
|-------|--------------|----------|-------|
| `sitting` | Sit at a desk, SenseCore on wrist | 3 min | Include subtle movements |
| `walking` | Walk at normal pace | 3 min | Indoor or outdoor |
| `running` | Jog at moderate pace | 3 min | Treadmill or outdoor |
| `cycling` | Ride a bicycle or stationary bike | 3 min | Steady cadence |

**Important:** Attach SenseCore to your wrist (use a watch strap or wristband mount).
The orientation must be consistent across all recordings.

### Step 2: Train the Model

Follow the same Edge Impulse workflow from Parts 2-3, with these adjustments:

| Parameter | Gesture Model | Fitness Model |
|-----------|--------------|--------------|
| Window size | 1000 ms | 2000 ms (activities are slower) |
| Window shift | 200 ms | 500 ms |
| ODR | 200 Hz | 100 Hz (sufficient for body motion) |
| Architecture | 2x Dense(20) | 2x Dense(30) (slightly more complex) |
| Epochs | 30 | 50 |

### Step 3: Deploy and Run

```cpp
/*
 * SenseCore - Fitness Activity Classifier
 *
 * Classifies: sitting, walking, running, cycling
 * Displays activity on WS2812B LED and serial monitor.
 */

#include <SenseCore_Fitness_inferencing.h>
#include <WiFi.h>
#include "icm42688.h"
#include "ws2812.h"

// WiFi credentials (for optional logging)
const char *WIFI_SSID = "your-network";
const char *WIFI_PASS = "your-password";

// Activity tracking
static const char *currentActivity = "unknown";
static unsigned long activityStartTime = 0;
static unsigned long activityDurations[4] = {0, 0, 0, 0};  // sit, walk, run, cycle

// LED colors for each activity
struct ActivityColor {
    const char *name;
    uint8_t r, g, b;
};

static const ActivityColor COLORS[] = {
    {"sitting",  0,   0,   128},  // Dim blue
    {"walking",  0,   255, 0  },  // Green
    {"running",  255, 128, 0  },  // Orange
    {"cycling",  128, 0,   255},  // Purple
};

void updateActivity(const char *newActivity) {
    if (strcmp(currentActivity, newActivity) == 0) return;

    // Log duration of previous activity
    unsigned long now = millis();
    if (activityStartTime > 0) {
        unsigned long duration = now - activityStartTime;
        for (int i = 0; i < 4; i++) {
            if (strcmp(currentActivity, COLORS[i].name) == 0) {
                activityDurations[i] += duration;
                break;
            }
        }
    }

    currentActivity = newActivity;
    activityStartTime = now;

    // Update LED color
    for (int i = 0; i < 4; i++) {
        if (strcmp(newActivity, COLORS[i].name) == 0) {
            ws2812_set_color(COLORS[i].r, COLORS[i].g, COLORS[i].b);
            break;
        }
    }

    // Print summary
    Serial.printf("\n--- Activity: %s ---\n", newActivity);
    Serial.println("Session totals:");
    for (int i = 0; i < 4; i++) {
        unsigned long secs = activityDurations[i] / 1000;
        Serial.printf("  %s: %lu:%02lu\n", COLORS[i].name,
                      secs / 60, secs % 60);
    }
}

void setup() {
    Serial.begin(115200);
    Serial.println("SenseCore Fitness Activity Classifier");

    icm42688_init();
    ws2812_init();

    // Optional: Connect to WiFi for data logging
    // WiFi.begin(WIFI_SSID, WIFI_PASS);
    // while (WiFi.status() != WL_CONNECTED) { delay(500); }
    // Serial.printf("WiFi connected: %s\n", WiFi.localIP().toString().c_str());

    Serial.println("Ready. Start moving!");
}

void loop() {
    // (Inference loop similar to gesture example)
    // ... collect samples, run classifier ...
    // On prediction:
    //   updateActivity(result.classification[max_ix].label);

    // Smoothing: only change activity if the same class is predicted
    // 3 times in a row (prevents flickering)
    static const char *candidates[3] = {NULL, NULL, NULL};
    static int cand_ix = 0;

    // After inference:
    // candidates[cand_ix++ % 3] = predicted_label;
    // if (candidates[0] == candidates[1] && candidates[1] == candidates[2]) {
    //     updateActivity(candidates[0]);
    // }
}
```

### Step 4: WiFi Data Logging (Optional)

Send activity data to a simple web dashboard:

```cpp
void logActivityToServer(const char *activity, float confidence) {
    if (WiFi.status() != WL_CONNECTED) return;

    HTTPClient http;
    http.begin("http://your-server:3000/api/activity");
    http.addHeader("Content-Type", "application/json");

    char json[128];
    snprintf(json, sizeof(json),
        "{\"device\":\"sensecore-01\",\"activity\":\"%s\","
        "\"confidence\":%.2f,\"timestamp\":%lu}",
        activity, confidence, millis());

    http.POST(json);
    http.end();
}
```

### Extending with Heart Rate Sensor

Connect a MAX30102 heart rate sensor via the Qwiic connector for a complete fitness
tracker:

```cpp
#include <MAX30105.h>       // SparkFun MAX30102 library
#include <heartRate.h>

MAX30105 heartSensor;

void setup() {
    // ... existing setup ...
    Wire.begin(20, 21);     // SDA=GPIO20, SCL=GPIO21 (Qwiic)
    heartSensor.begin(Wire, I2C_SPEED_FAST);
    heartSensor.setup();
}
```

See [Expanding with Qwiic](../06_Expanding_with_Qwiic.md) for details.

---

## Project C: Industrial Vibration Monitor

### Overview

Mount SenseCore on industrial machinery to detect abnormal vibrations. Use Edge Impulse's
anomaly detection to learn "normal" vibration patterns and alert when something changes.

### Why Vibration Monitoring?

| Benefit | Description |
|---------|-------------|
| Early fault detection | Bearing wear, imbalance, and misalignment create characteristic vibration patterns before catastrophic failure |
| Reduced downtime | Predictive maintenance prevents unexpected breakdowns |
| Cost savings | Catching a $50 bearing replacement avoids a $50,000 motor replacement |
| Continuous monitoring | Unlike periodic manual checks, always-on monitoring catches intermittent faults |

### Step 1: Configure High-Frequency Sampling

Industrial vibrations contain energy at much higher frequencies than human gestures.
Configure SenseCore for high-speed sampling:

```c
// Configure ICM-42688-P for vibration monitoring
icm42688_config_t vib_config = {
    .accel_range = ICM42688_ACCEL_RANGE_16G,  // Wide range for impacts
    .gyro_range  = ICM42688_GYRO_RANGE_2000DPS,
    .accel_odr   = ICM42688_ODR_4KHZ,         // 4 kHz sampling
    .gyro_odr    = ICM42688_ODR_4KHZ,
    .accel_bw    = ICM42688_ACCEL_BW_ODR_4,   // Anti-alias filter
    .use_fifo    = true,                       // Essential at high ODR
    .fifo_watermark = 256,                     // Interrupt every 256 bytes
};
icm42688_configure(&vib_config);
```

### Step 2: Collect Normal Operation Data

1. Mount SenseCore firmly on the machinery (bolted, not taped).
2. Record several hours of normal operation data using Edge Impulse.
3. Capture multiple operating conditions: startup, full speed, varying loads.

### Step 3: Train an Anomaly Detection Model

In Edge Impulse:

1. Create a new project.
2. Collect data labeled as `normal` (no anomaly classes needed).
3. Create an Impulse with:
   - **Window size:** 500 ms
   - **Processing block:** Spectral Analysis (higher FFT resolution for vibration)
   - **Learning block:** Anomaly Detection (K-means)

The anomaly detection model learns the feature space of "normal" vibration. Any sample
that falls far from the learned clusters is flagged as anomalous.

### Step 4: WiFi Alerts

```cpp
/*
 * SenseCore - Industrial Vibration Monitor
 *
 * Detects anomalous vibration patterns and sends alerts via WiFi/MQTT.
 */

#include <WiFi.h>
#include <PubSubClient.h>
#include <SenseCore_Vibration_inferencing.h>
#include "icm42688.h"
#include "ws2812.h"

// Network configuration
const char *WIFI_SSID = "factory-network";
const char *WIFI_PASS = "secure-password";
const char *MQTT_BROKER = "192.168.1.100";
const int   MQTT_PORT = 1883;
const char *MQTT_TOPIC_ALERT = "factory/machine01/alert";
const char *MQTT_TOPIC_DATA  = "factory/machine01/vibration";

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

// Anomaly tracking
static float anomalyScores[10];  // Rolling window of scores
static int scoreIndex = 0;
static bool alertActive = false;

void connectWiFi() {
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    Serial.printf("\nWiFi connected: %s\n", WiFi.localIP().toString().c_str());
}

void connectMQTT() {
    mqtt.setServer(MQTT_BROKER, MQTT_PORT);
    while (!mqtt.connected()) {
        Serial.println("Connecting to MQTT...");
        if (mqtt.connect("sensecore-vib-01")) {
            Serial.println("MQTT connected");
        } else {
            delay(2000);
        }
    }
}

void sendAlert(float anomalyScore) {
    char payload[256];
    snprintf(payload, sizeof(payload),
        "{"
        "\"device\":\"sensecore-vib-01\","
        "\"type\":\"vibration_anomaly\","
        "\"score\":%.3f,"
        "\"threshold\":0.5,"
        "\"timestamp\":%lu,"
        "\"message\":\"Anomalous vibration detected on Machine 01\""
        "}",
        anomalyScore, millis());

    mqtt.publish(MQTT_TOPIC_ALERT, payload);
    Serial.printf("ALERT sent: anomaly score = %.3f\n", anomalyScore);
}

void publishData(float anomalyScore, float rmsAccel) {
    char payload[128];
    snprintf(payload, sizeof(payload),
        "{\"score\":%.3f,\"rms\":%.4f,\"ts\":%lu}",
        anomalyScore, rmsAccel, millis());

    mqtt.publish(MQTT_TOPIC_DATA, payload);
}

void handleAnomalyResult(float anomalyScore) {
    // Store in rolling window
    anomalyScores[scoreIndex++ % 10] = anomalyScore;

    // Average the last 10 scores (smoothing)
    float avgScore = 0;
    for (int i = 0; i < 10; i++) avgScore += anomalyScores[i];
    avgScore /= 10.0f;

    // Check threshold
    if (avgScore > 0.5f && !alertActive) {
        alertActive = true;
        sendAlert(avgScore);
        ws2812_flash(255, 0, 0, 200);  // Red flash
    } else if (avgScore < 0.3f && alertActive) {
        alertActive = false;
        Serial.println("Anomaly cleared.");
        ws2812_set_color(0, 255, 0);   // Green = normal
    }

    // Periodic data publish (every 5 seconds)
    static unsigned long lastPublish = 0;
    if (millis() - lastPublish > 5000) {
        publishData(avgScore, 0);  // Add RMS calculation as needed
        lastPublish = millis();
    }
}

void setup() {
    Serial.begin(115200);
    Serial.println("SenseCore Vibration Monitor");

    icm42688_init();
    ws2812_init();
    ws2812_set_color(0, 255, 0);  // Green = normal

    connectWiFi();
    connectMQTT();

    Serial.println("Monitoring started.");
}

void loop() {
    mqtt.loop();

    // Reconnect if needed
    if (!mqtt.connected()) connectMQTT();

    // (Collect high-frequency samples, run anomaly inference)
    // On each inference result:
    //   handleAnomalyResult(result.anomaly);
}
```

### MQTT Dashboard Integration

The MQTT data can be visualized using any MQTT-compatible dashboard:

| Dashboard | Description | Setup Difficulty |
|-----------|-------------|-----------------|
| **Node-RED** | Flow-based visual programming | Easy |
| **Grafana + InfluxDB** | Professional time-series dashboards | Medium |
| **Home Assistant** | Smart home platform with MQTT | Easy |
| **Mosquitto + custom web app** | Lightweight, fully custom | Medium |

### Example Node-RED Flow

```
[MQTT In] --> [JSON Parse] --> [Switch: anomaly > 0.5] --> [Email Alert]
                           |
                           +--> [InfluxDB Write] --> [Grafana Dashboard]
```

### Mounting Recommendations

| Guideline | Reason |
|-----------|--------|
| Bolt the enclosure to the machine | Loose mounting attenuates high frequencies |
| Mount near bearings or drive shaft | Closest point to vibration source |
| Use a rigid metal enclosure | Plastic absorbs vibrations |
| Orient consistently | Same axis alignment for all machines |
| Protect from water and dust | Use IP65 enclosure for harsh environments |

---

## Ideas for Further Projects

### Gesture-Controlled Drone

- Map SenseCore gestures to drone commands via WiFi.
- Tilt for direction, punch to take off/land.
- Requires a drone with an open WiFi control API.

### Fall Detection for Elderly Care

- Detect sudden acceleration spikes followed by stillness.
- Send BLE or WiFi alert to caregiver's phone.
- Combine with anomaly detection for personal patterns.

### Musical Instrument (Air Drums / Air Guitar)

- Map accelerometer impacts to MIDI notes via BLE MIDI.
- Different gestures trigger different instruments.
- Combine with Qwiic pressure sensor for velocity sensitivity.

### Handwriting Recognition

- Tape SenseCore to a pen.
- Record IMU data while writing letters.
- Train a classifier for each letter of the alphabet.
- Higher complexity: use an RNN/LSTM model on Edge Impulse.

### Sports Technique Analysis

- Mount on a tennis racket, golf club, or baseball bat.
- Classify swing types and quality.
- Provide real-time feedback via LED color and BLE to a phone app.

### Sleep Position Monitoring

- Wear SenseCore on the wrist or chest.
- Classify: back, side, stomach, awake.
- Log position changes throughout the night.
- Correlate with sleep quality metrics.

### Smart Pet Activity Tracker

- Attach SenseCore to a pet collar.
- Classify: resting, walking, running, playing, scratching.
- Track daily activity levels via WiFi logging.

---

## Summary

| Project | Difficulty | Key Skills |
|---------|-----------|-----------|
| BLE Gesture Remote | Beginner | BLE HID, gesture mapping |
| Fitness Classifier | Intermediate | Multi-class classification, wearable design |
| Vibration Monitor | Advanced | High-frequency sampling, anomaly detection, MQTT |

Each project builds on the same core TinyML pipeline you learned in Parts 1-4. The
pattern is always the same:

1. **Collect data** specific to your application.
2. **Train a model** in Edge Impulse.
3. **Deploy** to SenseCore.
4. **Map predictions to actions** (BLE, WiFi, LED, buzzer, etc.).

The possibilities are limited only by the sensors you connect and the data you collect.

---

*SenseCore Documentation -- TinyML Pipeline, Part 5*
