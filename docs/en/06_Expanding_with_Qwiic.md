# Expanding with Qwiic

SenseCore includes a Qwiic / STEMMA QT connector for plug-and-play I2C sensor expansion.
This guide covers how to connect modules, popular compatible sensors, and how to combine
multiple sensors with IMU data for richer ML models.

---

## Table of Contents

1. [What Is Qwiic / STEMMA QT](#what-is-qwiic--stemma-qt)
2. [How to Connect Qwiic Modules](#how-to-connect-qwiic-modules)
3. [Popular Compatible Sensors](#popular-compatible-sensors)
4. [I2C Address Scanning Example](#i2c-address-scanning-example)
5. [Sensor Examples](#sensor-examples)
6. [Combining IMU Data with Other Sensors for ML](#combining-imu-data-with-other-sensors-for-ml)
7. [Daisy-Chaining Multiple Sensors](#daisy-chaining-multiple-sensors)

---

## What Is Qwiic / STEMMA QT

**Qwiic** (by SparkFun) and **STEMMA QT** (by Adafruit) are identical connector systems
for I2C sensors. They use a JST-SH 4-pin connector with the following standard pinout:

| Pin | Signal | Wire Color |
|-----|--------|-----------|
| 1 | GND | Black |
| 2 | 3.3V | Red |
| 3 | SDA | Blue |
| 4 | SCL | Yellow |

### Key Benefits

- **No soldering:** Keyed connectors prevent reversed connections.
- **3.3V standard:** All Qwiic devices operate at 3.3V logic -- safe for ESP32-S3.
- **Daisy-chainable:** Most modules have two connectors, allowing chained connections.
- **Huge ecosystem:** Hundreds of compatible sensor breakout boards from SparkFun,
  Adafruit, and third parties.

### SenseCore Qwiic Details

| Parameter | Value |
|-----------|-------|
| Connector | JST-SH 4-pin (1mm pitch) |
| I2C pins | SDA = GPIO20, SCL = GPIO21 |
| Pull-ups | 4.7k ohm to 3.3V (on SenseCore) |
| Bus speed | 100 kHz (default), 400 kHz (configurable) |
| Power | 3.3V from AP2112K regulator (shared with ESP32-S3) |
| Max current | ~100 mA available for Qwiic sensors (from regulator headroom) |

---

## How to Connect Qwiic Modules

### Step 1: Get a Qwiic Cable

Use a standard Qwiic cable (JST-SH to JST-SH, 1mm pitch). Common lengths:

| Length | Use Case |
|--------|----------|
| 50 mm | Sensor mounted near SenseCore |
| 100 mm | General purpose |
| 200 mm | Sensor in a separate enclosure |
| 500 mm | Maximum recommended for 400 kHz I2C |

### Step 2: Plug In

Simply connect the Qwiic cable between SenseCore's Qwiic port and the sensor module.
The keyed connector ensures correct orientation.

```
  SenseCore           Qwiic Cable             Sensor Module
  +----------+     +--------------+          +----------+
  |    [Qwiic]|====>|  JST-SH     |=========>|[Qwiic]   |
  |          |     +--------------+          |          |
  +----------+                               +----------+
```

### Step 3: Initialize in Code

```cpp
#include <Wire.h>

void setup() {
    // Initialize I2C on SenseCore's Qwiic pins
    Wire.begin(20, 21);           // SDA=GPIO20, SCL=GPIO21
    Wire.setClock(400000);        // 400 kHz fast mode (optional)
}
```

That is it. No soldering, no jumper wires, no level shifters.

---

## Popular Compatible Sensors

### Environmental Sensors

| Module | Measures | I2C Address | Library | Use Case |
|--------|----------|-------------|---------|----------|
| **BME280** | Temp, humidity, pressure | 0x76 / 0x77 | Adafruit_BME280 | Weather station, altitude |
| **BME688** | Temp, humidity, pressure, gas | 0x76 / 0x77 | Adafruit_BME680 | Air quality index |
| **SHT40** | Temp, humidity | 0x44 | Adafruit_SHT4x | High-accuracy humidity |
| **BMP390** | Temp, pressure | 0x77 / 0x76 | Adafruit_BMP3XX | Precision barometry |

### Distance and Proximity

| Module | Measures | I2C Address | Library | Use Case |
|--------|----------|-------------|---------|----------|
| **VL53L1X** | ToF distance (up to 4m) | 0x29 | SparkFun_VL53L1X | Gesture distance, level sensing |
| **APDS-9960** | Gesture, color, proximity | 0x39 | SparkFun_APDS9960 | Optical gestures, color detection |
| **VL6180X** | ToF distance (up to 20cm) | 0x29 | Adafruit_VL6180X | Close-range precision |

### Biometric Sensors

| Module | Measures | I2C Address | Library | Use Case |
|--------|----------|-------------|---------|----------|
| **MAX30102** | Heart rate, SpO2 | 0x57 | SparkFun MAX30105 | Fitness tracking |
| **MAX30101** | Heart rate, SpO2 (newer) | 0x57 | SparkFun MAX30105 | Wearable health |

### Displays

| Module | Type | I2C Address | Library | Use Case |
|--------|------|-------------|---------|----------|
| **SSD1306** | 128x64 OLED | 0x3C / 0x3D | Adafruit_SSD1306 | Status display |
| **SSD1315** | 128x64 OLED | 0x3C | Adafruit_SSD1306 | Newer OLED variant |

### Other Useful Modules

| Module | Function | I2C Address | Notes |
|--------|----------|-------------|-------|
| **NAU7802** | 24-bit ADC (load cell) | 0x2A | Weight/force measurement |
| **ADS1115** | 16-bit ADC (4 channel) | 0x48-0x4B | Analog sensor expansion |
| **DRV2605L** | Haptic motor driver | 0x5A | Vibration feedback |
| **TCA9548A** | I2C multiplexer | 0x70-0x77 | Connect multiple same-address devices |

---

## I2C Address Scanning Example

When connecting a new Qwiic module, use this scanner sketch to verify the connection
and discover the I2C address.

```cpp
/*
 * SenseCore - I2C Address Scanner
 *
 * Scans the I2C bus on the Qwiic port and reports all detected devices.
 */

#include <Wire.h>

void setup() {
    Serial.begin(115200);
    while (!Serial) { delay(10); }

    Wire.begin(20, 21);  // SDA=GPIO20, SCL=GPIO21
    Serial.println("\nSenseCore I2C Scanner");
    Serial.println("Scanning...\n");

    int devicesFound = 0;

    for (byte addr = 1; addr < 127; addr++) {
        Wire.beginTransmission(addr);
        byte error = Wire.endTransmission();

        if (error == 0) {
            Serial.printf("  Device found at address 0x%02X", addr);

            // Identify common devices
            switch (addr) {
                case 0x29: Serial.print("  (VL53L1X / VL6180X)"); break;
                case 0x39: Serial.print("  (APDS-9960)"); break;
                case 0x3C: Serial.print("  (SSD1306 OLED)"); break;
                case 0x3D: Serial.print("  (SSD1306 OLED alt)"); break;
                case 0x44: Serial.print("  (SHT40)"); break;
                case 0x48: Serial.print("  (ADS1115)"); break;
                case 0x57: Serial.print("  (MAX30102)"); break;
                case 0x5A: Serial.print("  (DRV2605L)"); break;
                case 0x76: Serial.print("  (BME280 / BMP390)"); break;
                case 0x77: Serial.print("  (BME280 / BMP390 alt)"); break;
            }

            Serial.println();
            devicesFound++;
        }
    }

    if (devicesFound == 0) {
        Serial.println("  No I2C devices found.");
        Serial.println("  Check cable connection and power.");
    } else {
        Serial.printf("\n%d device(s) found.\n", devicesFound);
    }
}

void loop() {
    delay(5000);
}
```

---

## Sensor Examples

### BME280: Temperature, Humidity, and Pressure

```cpp
#include <Wire.h>
#include <Adafruit_BME280.h>

Adafruit_BME280 bme;

void setup() {
    Serial.begin(115200);
    Wire.begin(20, 21);

    if (!bme.begin(0x76, &Wire)) {
        Serial.println("BME280 not found!");
        while (1) delay(10);
    }
    Serial.println("BME280 connected.");
}

void loop() {
    Serial.printf("Temp: %.1f C | Humidity: %.1f%% | Pressure: %.1f hPa\n",
                  bme.readTemperature(),
                  bme.readHumidity(),
                  bme.readPressure() / 100.0f);
    delay(1000);
}
```

### VL53L1X: Time-of-Flight Distance

```cpp
#include <Wire.h>
#include <SparkFun_VL53L1X.h>

SFEVL53L1X distSensor;

void setup() {
    Serial.begin(115200);
    Wire.begin(20, 21);

    if (distSensor.begin() != 0) {
        Serial.println("VL53L1X not found!");
        while (1) delay(10);
    }
    distSensor.startRanging();
    Serial.println("VL53L1X ranging started.");
}

void loop() {
    while (!distSensor.checkForDataReady()) delay(1);

    int distance = distSensor.getDistance();
    distSensor.clearInterrupt();

    Serial.printf("Distance: %d mm\n", distance);
    delay(100);
}
```

### MAX30102: Heart Rate

```cpp
#include <Wire.h>
#include <MAX30105.h>
#include <heartRate.h>

MAX30105 particleSensor;
const byte RATE_SIZE = 4;
byte rates[RATE_SIZE];
byte rateSpot = 0;
long lastBeat = 0;
float beatsPerMinute;
int beatAvg;

void setup() {
    Serial.begin(115200);
    Wire.begin(20, 21);

    if (!particleSensor.begin(Wire, I2C_SPEED_FAST)) {
        Serial.println("MAX30102 not found!");
        while (1) delay(10);
    }
    particleSensor.setup();
    particleSensor.setPulseAmplitudeRed(0x0A);
    Serial.println("Place finger on sensor...");
}

void loop() {
    long irValue = particleSensor.getIR();

    if (checkForBeat(irValue)) {
        long delta = millis() - lastBeat;
        lastBeat = millis();
        beatsPerMinute = 60 / (delta / 1000.0);

        if (beatsPerMinute < 255 && beatsPerMinute > 20) {
            rates[rateSpot++ % RATE_SIZE] = (byte)beatsPerMinute;
            beatAvg = 0;
            for (byte x = 0; x < RATE_SIZE; x++) beatAvg += rates[x];
            beatAvg /= RATE_SIZE;
        }
    }

    if (irValue < 50000) {
        Serial.println("No finger detected");
    } else {
        Serial.printf("BPM: %.1f | Avg: %d\n", beatsPerMinute, beatAvg);
    }
    delay(20);
}
```

---

## Combining IMU Data with Other Sensors for ML

Adding Qwiic sensor data to your ML pipeline creates richer models that can distinguish
scenarios the IMU alone cannot.

### Example: Activity Classification + Environment

| Sensor | Data Added | ML Benefit |
|--------|-----------|-----------|
| IMU (built-in) | Motion pattern | Base activity classification |
| BME280 (Qwiic) | Temperature, humidity | Distinguish indoor/outdoor |
| VL53L1X (Qwiic) | Distance to ground | Detect stairs vs flat walking |
| MAX30102 (Qwiic) | Heart rate | Correlate effort with motion |

### How to Add Extra Sensor Data to Edge Impulse

Modify the data forwarder output to include additional axes:

```cpp
// In data collection mode, stream IMU + BME280
void streamData() {
    float ax, ay, az, gx, gy, gz;
    imu_read_scaled(&ax, &ay, &az, &gx, &gy, &gz);

    float temp = bme.readTemperature();
    float hum  = bme.readHumidity();

    // 8 axes: 6 IMU + temp + humidity
    Serial.printf("%.3f,%.3f,%.3f,%.1f,%.1f,%.1f,%.1f,%.1f\n",
                  ax, ay, az, gx, gy, gz, temp, hum);
}
```

Then configure the Edge Impulse Data Forwarder with the additional axis names.

---

## Daisy-Chaining Multiple Sensors

Most Qwiic breakout boards have two connectors, allowing daisy-chain connections.

### Physical Connection

```
  SenseCore --> [Cable] --> Sensor A --> [Cable] --> Sensor B --> [Cable] --> Sensor C
                            (0x76)                  (0x57)                  (0x3C)
                            BME280                  MAX30102               SSD1306 OLED
```

### Rules for Daisy-Chaining

1. **Each device must have a unique I2C address.** Two BME280s on the same bus will
   conflict unless one is configured to use address 0x77.
2. **Total cable length:** Keep the combined cable length under 50 cm at 400 kHz, or
   under 1 meter at 100 kHz.
3. **Power budget:** All Qwiic devices share the 3.3V rail. Total current should not
   exceed ~100 mA. Most sensors draw 1-5 mA each.
4. **Pull-up resistors:** SenseCore has 4.7k pull-ups on the bus. Additional modules
   may add their own pull-ups. If you chain more than 4-5 modules, the combined
   pull-up resistance may become too low. Remove extra pull-ups from module boards if
   needed.

### I2C Multiplexer for Address Conflicts

If you need multiple sensors with the same address (e.g., two VL53L1X distance sensors),
use the **TCA9548A I2C multiplexer**:

```cpp
#include <Wire.h>

#define MUX_ADDR  0x70

void selectMuxChannel(uint8_t channel) {
    Wire.beginTransmission(MUX_ADDR);
    Wire.write(1 << channel);  // Enable one channel at a time
    Wire.endTransmission();
}

void setup() {
    Wire.begin(20, 21);

    // Read sensor on channel 0
    selectMuxChannel(0);
    // ... talk to VL53L1X #1 at 0x29 ...

    // Read sensor on channel 1
    selectMuxChannel(1);
    // ... talk to VL53L1X #2 at 0x29 ...
}
```

The TCA9548A provides 8 independent I2C channels, all accessible through SenseCore's
single Qwiic port.

---

## Summary

| Topic | Key Point |
|-------|-----------|
| Connector | JST-SH 4-pin, 3.3V I2C, no soldering |
| Pins | SDA=GPIO20, SCL=GPIO21 |
| Ecosystem | Hundreds of Qwiic/STEMMA QT breakout boards available |
| Best for ML | Add environmental, biometric, or distance data alongside IMU |
| Daisy-chaining | Up to ~5 modules, watch for address conflicts and cable length |
| Address conflicts | Use TCA9548A I2C multiplexer |

---

*SenseCore Documentation -- Expanding with Qwiic*
