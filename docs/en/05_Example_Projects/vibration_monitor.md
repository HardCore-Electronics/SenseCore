# Example Project: Vibration Monitor

Monitor industrial machinery for abnormal vibrations using SenseCore's high-frequency
IMU sampling and Edge Impulse anomaly detection, with WiFi/MQTT alerts and a
visualization dashboard.

---

## Table of Contents

1. [Overview](#overview)
2. [Industrial Use Case](#industrial-use-case)
3. [Hardware Setup](#hardware-setup)
4. [High-Frequency Data Collection](#high-frequency-data-collection)
5. [Anomaly Detection with Edge Impulse](#anomaly-detection-with-edge-impulse)
6. [WiFi/MQTT Alerts](#wifimqtt-alerts)
7. [Dashboard Visualization](#dashboard-visualization)
8. [Complete Code](#complete-code)

---

## Overview

| Feature | Implementation |
|---------|---------------|
| Sampling rate | 4 kHz (accelerometer only) |
| Detection method | Edge Impulse anomaly detection (K-means) |
| Connectivity | WiFi + MQTT |
| Alert mechanism | MQTT publish + LED flash |
| Dashboard | Grafana + InfluxDB (or Node-RED) |
| Power | USB-powered (industrial, always-on) |

---

## Industrial Use Case

### The Problem

Machinery such as pumps, motors, fans, and compressors develop vibration signatures that
change as components wear. A bearing approaching failure, a shaft becoming misaligned,
or a blade going out of balance all produce distinctive vibration changes.

Traditional approach: A technician walks around with a handheld vibration analyzer once
a month. Between visits, faults go undetected.

### The SenseCore Solution

Mount SenseCore directly on the machine. It continuously monitors vibration at 4 kHz,
runs anomaly detection on-device, and sends MQTT alerts the moment something changes.

```
  +----------+     +----------+     +----------+     +----------+
  | Machine  |     | SenseCore|     | WiFi/MQTT|     | Dashboard|
  | Vibration|---->| IMU 4kHz |---->| Alert    |---->| Grafana  |
  |          |     | Anomaly  |     |          |     | Operator |
  +----------+     | Detection|     +----------+     +----------+
                   +----------+
```

### What SenseCore Can Detect

| Fault Type | Vibration Signature | Typical Frequency |
|-----------|-------------------|------------------|
| Unbalance | 1x rotating speed | 25-100 Hz |
| Misalignment | 2x rotating speed | 50-200 Hz |
| Bearing wear | High-freq bursts | 500-2000 Hz |
| Looseness | Sub-harmonics | 0.5x speed |
| Blade pass | N x rotating speed | 100-1000 Hz |

The ICM-42688-P's 4 kHz ODR captures frequencies up to 2 kHz (Nyquist), covering
most common machinery faults.

---

## Hardware Setup

### Mounting

Proper mounting is critical for accurate vibration measurement.

| Requirement | Method |
|-------------|--------|
| Rigid attachment | Bolt SenseCore's enclosure to the machine housing |
| Close to source | Mount near bearings, drive shaft, or motor housing |
| Consistent orientation | Mark the enclosure with an arrow indicating the measurement axis |
| Environmental protection | Use an IP65 plastic or metal enclosure |

```
  Motor Housing (cross section):

       +------------------------+
       |    MOTOR               |
       |        +--------+      |
       |        | Bearing|      |
       |        +---||---+      |
       +------------||---------+
                    ||
              +-----||-----+
              | SenseCore  |  <-- Mounted directly on bearing housing
              | (in case)  |      Bolted with M2.5 screws
              +------------+
```

### Power Supply

For industrial monitoring, use a USB power supply rather than battery:

- 5V/1A USB adapter
- USB-C cable rated for the environment (oil/heat resistant if needed)
- Optional: PoE-to-USB adapter for centralized power

### Cable Routing

Keep the USB cable secured with cable ties or conduit. A loose cable on machinery is a
safety hazard.

---

## High-Frequency Data Collection

### Configure SenseCore for 4 kHz Sampling

The default 200 Hz is insufficient for vibration analysis. Configure the IMU for 4 kHz:

```cpp
#include "icm42688.h"

void configureForVibration() {
    icm42688_config_t config = {
        .accel_range   = ICM42688_ACCEL_RANGE_16G,   // Wide range for impacts
        .gyro_range    = ICM42688_GYRO_RANGE_2000DPS,
        .accel_odr     = ICM42688_ODR_4KHZ,          // 4 kHz
        .gyro_odr      = ICM42688_ODR_4KHZ,
        .use_fifo      = true,                        // Must use FIFO at 4 kHz
        .fifo_watermark = 480,                        // 40 samples * 12 bytes
        .spi_speed_mhz = 16,                          // Faster SPI for throughput
    };
    icm42688_configure(&config);
}
```

### Why Use FIFO at High ODR

At 4 kHz, a new sample is available every 250 microseconds. Without FIFO, the CPU must
read the sensor every 250 us without interruption -- impossible if ML inference is also
running.

With FIFO:
1. IMU stores samples in its hardware buffer.
2. When the watermark is reached, INT1 fires.
3. CPU reads a burst of samples via SPI.
4. CPU has ~10 ms between bursts for inference and communication.

```
  Without FIFO:                 With FIFO:
  CPU reads every 250us         CPU reads burst every 10ms
  |.|.|.|.|.|.|.|.|.|.|         |.........|BURST|.........|BURST|
  No time for anything else     Plenty of time for ML + WiFi
```

### FIFO Reading Code

```cpp
#define FIFO_BATCH_SIZE  40  // Samples per FIFO read

static icm42688_raw_data_t fifo_buffer[FIFO_BATCH_SIZE];

void readFIFO() {
    uint16_t samples_read = 0;
    esp_err_t err = icm42688_read_fifo(fifo_buffer, FIFO_BATCH_SIZE,
                                        &samples_read);
    if (err != ESP_OK || samples_read == 0) return;

    for (int i = 0; i < samples_read; i++) {
        float ax = fifo_buffer[i].accel_x / 2048.0f;  // +/-16g sensitivity
        float ay = fifo_buffer[i].accel_y / 2048.0f;
        float az = fifo_buffer[i].accel_z / 2048.0f;

        // Add to inference buffer
        addSampleToInferenceBuffer(ax, ay, az);
    }
}
```

---

## Anomaly Detection with Edge Impulse

### Why Anomaly Detection?

For vibration monitoring, you typically do not know what "bad" looks like in advance.
New fault types appear that were never in the training data. Anomaly detection only
needs examples of "normal" -- anything that deviates is flagged.

### Training Steps

1. **Collect normal data:** Mount SenseCore and record several hours of normal operation.
   Include startup, shutdown, varying loads, and different speeds.

2. **Create an Impulse:**
   - Input: 500 ms window, 250 ms shift, 4000 Hz
   - Processing: Spectral Analysis (FFT length 512, higher resolution for vibration)
   - Learning: **Anomaly Detection (K-means)**

3. **Configure K-means:**
   - Number of clusters: 32
   - These clusters define the "normal" vibration feature space.

4. **Train:** Click "Start training." The model learns the boundaries of normal behavior.

5. **Validate:** Introduce known faults (if possible) and verify detection.

### Anomaly Score Interpretation

| Score | Meaning | Action |
|-------|---------|--------|
| 0.0 - 0.3 | Normal operation | No action |
| 0.3 - 0.5 | Slight deviation | Log, monitor trend |
| 0.5 - 0.8 | Significant anomaly | Send alert |
| 0.8 - 1.0 | Severe anomaly | Urgent alert, consider shutdown |

---

## WiFi/MQTT Alerts

### MQTT Broker Setup

Install Mosquitto (MQTT broker) on a server or Raspberry Pi:

```bash
# Ubuntu / Debian
sudo apt install mosquitto mosquitto-clients

# Start the broker
sudo systemctl start mosquitto
```

### Topic Structure

```
factory/
  machine01/
    vibration/      # Periodic vibration data (RMS, peak freq)
    alert/          # Anomaly alerts
    status/         # Device health (uptime, battery, temp)
  machine02/
    vibration/
    alert/
    status/
```

### Alert Payload Format

```json
{
    "device": "sensecore-vib-01",
    "machine": "pump-03",
    "type": "vibration_anomaly",
    "score": 0.73,
    "rms_g": 2.41,
    "peak_freq_hz": 147.5,
    "timestamp": 1709500000,
    "message": "Anomalous vibration on Pump 03 - bearing axis"
}
```

### MQTT Client Code

```cpp
#include <WiFi.h>
#include <PubSubClient.h>

const char *MQTT_BROKER = "192.168.1.100";
const int   MQTT_PORT   = 1883;
const char *TOPIC_DATA  = "factory/machine01/vibration";
const char *TOPIC_ALERT = "factory/machine01/alert";
const char *TOPIC_STATUS = "factory/machine01/status";

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

void setupMQTT() {
    mqtt.setServer(MQTT_BROKER, MQTT_PORT);
    mqtt.setBufferSize(512);  // For larger payloads
}

bool ensureMQTTConnected() {
    if (mqtt.connected()) return true;
    Serial.println("Reconnecting MQTT...");
    if (mqtt.connect("sensecore-vib-01")) {
        Serial.println("MQTT connected");
        // Publish online status
        mqtt.publish(TOPIC_STATUS,
            "{\"status\":\"online\",\"firmware\":\"1.0.0\"}",
            true);  // Retained message
        return true;
    }
    return false;
}

void publishVibrationData(float rmsAccel, float peakFreq,
                          float anomalyScore) {
    if (!ensureMQTTConnected()) return;

    char payload[256];
    snprintf(payload, sizeof(payload),
        "{\"rms\":%.4f,\"peak_hz\":%.1f,\"anomaly\":%.3f,"
        "\"ts\":%lu}",
        rmsAccel, peakFreq, anomalyScore, millis() / 1000);

    mqtt.publish(TOPIC_DATA, payload);
}

void publishAlert(float anomalyScore, float rmsAccel) {
    if (!ensureMQTTConnected()) return;

    char payload[256];
    snprintf(payload, sizeof(payload),
        "{\"type\":\"vibration_anomaly\",\"score\":%.3f,"
        "\"rms\":%.4f,\"ts\":%lu,"
        "\"message\":\"Anomalous vibration detected\"}",
        anomalyScore, rmsAccel, millis() / 1000);

    mqtt.publish(TOPIC_ALERT, payload);
}
```

---

## Dashboard Visualization

### Option 1: Grafana + InfluxDB

This provides professional time-series visualization.

#### Install InfluxDB and Grafana

```bash
# InfluxDB
sudo apt install influxdb
sudo systemctl start influxdb

# Grafana
sudo apt install grafana
sudo systemctl start grafana-server
```

#### Bridge MQTT to InfluxDB (using Telegraf)

```toml
# /etc/telegraf/telegraf.conf

[[inputs.mqtt_consumer]]
  servers = ["tcp://localhost:1883"]
  topics = ["factory/+/vibration"]
  data_format = "json"
  json_time_key = "ts"
  json_time_format = "unix"

[[outputs.influxdb]]
  urls = ["http://localhost:8086"]
  database = "factory_monitoring"
```

#### Create a Grafana Dashboard

1. Open Grafana at `http://your-server:3000`.
2. Add InfluxDB as a data source.
3. Create a dashboard with panels:
   - **RMS Vibration** (line chart over time)
   - **Anomaly Score** (line chart with threshold line at 0.5)
   - **Peak Frequency** (shows dominant vibration frequency)
   - **Alert History** (table of anomaly events)

### Option 2: Node-RED (Simpler)

```
[MQTT In] --> [JSON] --> [Chart] --> [Dashboard]
                    +--> [Switch: score > 0.5] --> [Notification]
```

---

## Complete Code

```cpp
/*
 * SenseCore - Industrial Vibration Monitor
 *
 * Features:
 *   - 4 kHz accelerometer sampling via FIFO
 *   - Edge Impulse anomaly detection
 *   - MQTT data publishing and alerts
 *   - LED status indication
 *
 * Board: ESP32S3 Dev Module (ESP-IDF or Arduino)
 */

#include <WiFi.h>
#include <PubSubClient.h>
#include <SenseCore_Vibration_inferencing.h>
#include <SPI.h>
#include <math.h>

// ---- Network Configuration ----
const char *WIFI_SSID    = "factory-network";
const char *WIFI_PASS    = "secure-password";
const char *MQTT_BROKER  = "192.168.1.100";
const int   MQTT_PORT    = 1883;
const char *TOPIC_DATA   = "factory/machine01/vibration";
const char *TOPIC_ALERT  = "factory/machine01/alert";

// ---- Thresholds ----
#define ANOMALY_WARN_THRESHOLD   0.5f
#define ANOMALY_ALERT_THRESHOLD  0.8f
#define DATA_PUBLISH_INTERVAL_MS 5000
#define ALERT_COOLDOWN_MS        60000   // 1 min between alerts

// ---- Pin Definitions ----
#define IMU_CS   16
#define IMU_SCK  17
#define IMU_MOSI 18
#define IMU_MISO 19
#define LED_PIN  48

// ---- IMU Registers ----
#define REG_WHO_AM_I       0x75
#define REG_PWR_MGMT0      0x4E
#define REG_ACCEL_CONFIG0  0x50
#define REG_GYRO_CONFIG0   0x4F
#define REG_FIFO_CONFIG    0x16
#define REG_FIFO_DATA      0x30
#define REG_FIFO_COUNTH    0x2E
#define REG_ACCEL_DATA_X1  0x1F

// ---- Globals ----
SPIClass imuSPI(HSPI);
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

static float inferenceBuffer[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
static int bufferIndex = 0;

static float rmsHistory[10] = {0};
static int rmsIndex = 0;
static float anomalyHistory[10] = {0};
static int anomalyIndex = 0;

static unsigned long lastPublishTime = 0;
static unsigned long lastAlertTime = 0;
static bool alertActive = false;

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

void imu_read_burst(uint8_t reg, uint8_t *buf, uint16_t len) {
    digitalWrite(IMU_CS, LOW);
    imuSPI.transfer(reg | 0x80);
    for (uint16_t i = 0; i < len; i++) {
        buf[i] = imuSPI.transfer(0x00);
    }
    digitalWrite(IMU_CS, HIGH);
}

// ---- IMU Initialization for Vibration ----
void initIMU() {
    pinMode(IMU_CS, OUTPUT);
    digitalWrite(IMU_CS, HIGH);
    imuSPI.begin(IMU_SCK, IMU_MISO, IMU_MOSI, IMU_CS);
    imuSPI.beginTransaction(SPISettings(16000000, MSBFIRST, SPI_MODE0));

    uint8_t who = imu_read_reg(REG_WHO_AM_I);
    Serial.printf("ICM-42688-P WHO_AM_I: 0x%02X %s\n",
                  who, (who == 0x47) ? "OK" : "ERROR");

    // Accel: +/-16g, 4 kHz; Gyro: off (save power)
    imu_write_reg(REG_ACCEL_CONFIG0, 0x04);  // +/-16g, 4 kHz
    imu_write_reg(REG_PWR_MGMT0, 0x03);      // Accel low-noise, gyro off
    delay(50);

    Serial.println("IMU configured: +/-16g, 4 kHz, FIFO enabled");
}

// ---- RMS Calculation ----
float calculateRMS(const float *data, int count) {
    float sum = 0;
    for (int i = 0; i < count; i++) {
        sum += data[i] * data[i];
    }
    return sqrtf(sum / count);
}

// ---- Networking ----
void connectWiFi() {
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    Serial.print("WiFi");
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    Serial.printf(" connected: %s\n", WiFi.localIP().toString().c_str());
}

void connectMQTT() {
    mqtt.setServer(MQTT_BROKER, MQTT_PORT);
    mqtt.setBufferSize(512);
    while (!mqtt.connected()) {
        if (mqtt.connect("sensecore-vib-01")) {
            Serial.println("MQTT connected");
            mqtt.publish("factory/machine01/status",
                        "{\"status\":\"online\"}", true);
        } else {
            delay(2000);
        }
    }
}

// ---- LED Indicators ----
void setStatusLED(float anomalyScore) {
    if (anomalyScore > ANOMALY_ALERT_THRESHOLD) {
        neopixelWrite(LED_PIN, 255, 0, 0);    // Red: severe
    } else if (anomalyScore > ANOMALY_WARN_THRESHOLD) {
        neopixelWrite(LED_PIN, 255, 255, 0);  // Yellow: warning
    } else {
        neopixelWrite(LED_PIN, 0, 255, 0);    // Green: normal
    }
}

// ---- Data Collection Task ----
void dataCollectionTask(void *param) {
    while (1) {
        // Read accelerometer at 4 kHz
        uint8_t buf[6];
        imu_read_burst(REG_ACCEL_DATA_X1, buf, 6);

        float ax = (int16_t)(buf[0] << 8 | buf[1]) / 2048.0f;
        float ay = (int16_t)(buf[2] << 8 | buf[3]) / 2048.0f;
        float az = (int16_t)(buf[4] << 8 | buf[5]) / 2048.0f;

        // For vibration, we often only use accel (no gyro)
        // Pad with zeros for gyro if model expects 6 axes
        if (bufferIndex < EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE) {
            inferenceBuffer[bufferIndex++] = ax;
            inferenceBuffer[bufferIndex++] = ay;
            inferenceBuffer[bufferIndex++] = az;
        }

        delayMicroseconds(250);  // 4 kHz
    }
}

// ---- Inference Task ----
void inferenceTask(void *param) {
    while (1) {
        // Wait for buffer to fill
        while (bufferIndex < EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }

        // Copy buffer and reset index
        float localBuffer[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
        memcpy(localBuffer, inferenceBuffer,
               sizeof(float) * EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE);
        bufferIndex = 0;

        // Calculate RMS of this window
        float rms = calculateRMS(localBuffer,
                                  EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE);
        rmsHistory[rmsIndex++ % 10] = rms;

        // Run anomaly detection
        signal_t signal;
        numpy::signal_from_buffer(localBuffer,
            EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE, &signal);

        ei_impulse_result_t result = { 0 };
        if (run_classifier(&signal, &result, false) != EI_IMPULSE_OK) {
            continue;
        }

        float anomalyScore = result.anomaly;
        anomalyHistory[anomalyIndex++ % 10] = anomalyScore;

        // Average anomaly score (smoothing)
        float avgAnomaly = 0;
        for (int i = 0; i < 10; i++) avgAnomaly += anomalyHistory[i];
        avgAnomaly /= 10.0f;

        // Update LED
        setStatusLED(avgAnomaly);

        // Serial output
        Serial.printf("RMS: %.4f g | Anomaly: %.3f (avg: %.3f) %s\n",
                      rms, anomalyScore, avgAnomaly,
                      avgAnomaly > ANOMALY_WARN_THRESHOLD ? "** WARNING **" : "OK");

        // MQTT publish (periodic)
        unsigned long now = millis();
        if (now - lastPublishTime > DATA_PUBLISH_INTERVAL_MS) {
            char payload[256];
            snprintf(payload, sizeof(payload),
                "{\"rms\":%.4f,\"anomaly\":%.3f,\"avg_anomaly\":%.3f,"
                "\"ts\":%lu}",
                rms, anomalyScore, avgAnomaly, now / 1000);
            mqtt.publish(TOPIC_DATA, payload);
            lastPublishTime = now;
        }

        // Alert (with cooldown)
        if (avgAnomaly > ANOMALY_WARN_THRESHOLD &&
            (now - lastAlertTime) > ALERT_COOLDOWN_MS) {
            char alert[256];
            snprintf(alert, sizeof(alert),
                "{\"type\":\"vibration_anomaly\","
                "\"score\":%.3f,\"rms\":%.4f,"
                "\"severity\":\"%s\","
                "\"ts\":%lu}",
                avgAnomaly, rms,
                avgAnomaly > ANOMALY_ALERT_THRESHOLD ? "critical" : "warning",
                now / 1000);
            mqtt.publish(TOPIC_ALERT, alert);
            lastAlertTime = now;
            Serial.println(">>> ALERT SENT <<<");
        }
    }
}

// ---- Setup ----
void setup() {
    Serial.begin(115200);
    delay(500);
    Serial.println("SenseCore Industrial Vibration Monitor");

    initIMU();
    connectWiFi();
    connectMQTT();

    neopixelWrite(LED_PIN, 0, 255, 0);  // Green = starting normal

    // Start tasks
    xTaskCreatePinnedToCore(dataCollectionTask, "data", 4096,
                            NULL, 2, NULL, 1);
    xTaskCreatePinnedToCore(inferenceTask, "inference", 16384,
                            NULL, 1, NULL, 0);

    Serial.println("Monitoring started. Green=normal, Yellow=warn, Red=alert");
}

// ---- Main Loop: MQTT keepalive ----
void loop() {
    mqtt.loop();
    if (!mqtt.connected()) connectMQTT();
    delay(100);
}
```

---

*SenseCore Documentation -- Example Project: Vibration Monitor*
