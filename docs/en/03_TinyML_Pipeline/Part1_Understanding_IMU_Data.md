# Part 1: Understanding IMU Data

Before you can train a machine learning model to recognize gestures, you need to
understand what an inertial measurement unit (IMU) actually measures and how that data
relates to physical motion. This guide covers the fundamentals.

---

## Table of Contents

1. [What Accelerometers Measure](#what-accelerometers-measure)
2. [What Gyroscopes Measure](#what-gyroscopes-measure)
3. [Coordinate System on SenseCore](#coordinate-system-on-sensecore)
4. [Sampling Rate, ODR, and Why It Matters](#sampling-rate-odr-and-why-it-matters)
5. [Visualizing Data with Arduino Serial Plotter](#visualizing-data-with-arduino-serial-plotter)
6. [Code Example: Stream Raw IMU Data](#code-example-stream-raw-imu-data)
7. [Feature Extraction Concepts](#feature-extraction-concepts)
8. [Why Raw Data Is Not Directly Useful for ML](#why-raw-data-is-not-directly-useful-for-ml)
9. [Exercise: Record and Observe Patterns](#exercise-record-and-observe-patterns)

---

## What Accelerometers Measure

An accelerometer measures **linear acceleration** along one or more axes. The ICM-42688-P
on SenseCore is a 3-axis accelerometer, measuring acceleration along X, Y, and Z
simultaneously.

### The Key Concept: Acceleration Includes Gravity

When SenseCore is sitting flat on a table, perfectly still, the accelerometer does **not**
read zero. It reads approximately:

```
  X:  0.00 g
  Y:  0.00 g
  Z: +1.00 g    <-- Gravity!
```

This is because the accelerometer measures the force opposing gravity (the table pushing
up on the board). This is called **proper acceleration** or **specific force**.

### Visualizing the Three Axes

```
         +Z (up)
          ^
          |
          |
          +-------> +X (right)
         /
        /
       v
      +Y (forward)

  Sitting flat on table:
  +-----------+
  |  SenseCore|  X ~ 0g
  |     ___   |  Y ~ 0g
  |    |USB|  |  Z ~ +1g (gravity)
  +-----------+
  ===============  (table surface)
```

### What Happens During Motion

| Scenario | X | Y | Z |
|----------|---|---|---|
| Flat on table, still | ~0 g | ~0 g | ~+1.0 g |
| Tilted 45 deg right | ~+0.7 g | ~0 g | ~+0.7 g |
| Upside down, still | ~0 g | ~0 g | ~-1.0 g |
| Shaken left-right | oscillating | ~0 g | ~+1.0 g |
| Free fall | ~0 g | ~0 g | ~0 g |
| Quick punch forward | ~0 g | spike >2 g | ~+1.0 g |

### Units

- **g** (gravitational acceleration): 1g = 9.81 m/s^2
- The ICM-42688-P can be configured for ranges of +/-2g, +/-4g, +/-8g, or +/-16g
- Higher range = lower sensitivity but captures stronger impacts
- Default on SenseCore: **+/-4g** (good balance for gesture recognition)

---

## What Gyroscopes Measure

A gyroscope measures **angular velocity** -- how fast the device is rotating around each
axis. It does NOT measure the current angle; it measures the rate of change of that angle.

```
         +Z (yaw)
          ^   Rotation around Z: turning left/right
          |
          |
          +-------> +X (roll)
         /           Rotation around X: tilting side to side
        /
       v
      +Y (pitch)
       Rotation around Y: tilting forward/back
```

### Example Readings

| Scenario | Gyro X | Gyro Y | Gyro Z |
|----------|--------|--------|--------|
| Still on table | ~0 dps | ~0 dps | ~0 dps |
| Rotating clockwise (top view) | ~0 dps | ~0 dps | ~-90 dps |
| Tilting forward slowly | ~0 dps | ~+30 dps | ~0 dps |
| Waving side to side | oscillating | ~0 dps | oscillating |
| Drawing a circle | oscillating | oscillating | oscillating |

### Units

- **dps** (degrees per second): how many degrees the device rotates in one second
- Ranges: +/-250, +/-500, +/-1000, +/-2000 dps
- Default on SenseCore: **+/-500 dps** (suitable for hand gestures)

---

## Coordinate System on SenseCore

The ICM-42688-P axis orientation on SenseCore follows the standard convention printed on
the chip. When the board is held with the USB-C port at the top:

```
                USB-C (top)
            +------ X ------+
            |       ^       |
            |       |       |
            |  Y <--+       |
            |      (Z out   |
            |    of board)  |
            +---------------+
                 (bottom)

  Positive directions:
    X: toward the right edge
    Y: toward the top (USB port)
    Z: out of the board (toward you, when viewing from top)

  Right-hand rule applies for gyroscope:
    Curl fingers of right hand in direction of rotation,
    thumb points in direction of positive angular velocity.
```

### Practical Orientation Guide

| Board Position | Accel X | Accel Y | Accel Z |
|---------------|---------|---------|---------|
| Flat, face up | 0 | 0 | +1g |
| Flat, face down | 0 | 0 | -1g |
| USB-C pointing up (portrait) | 0 | +1g | 0 |
| USB-C pointing down | 0 | -1g | 0 |
| Right edge down | +1g | 0 | 0 |
| Left edge down | -1g | 0 | 0 |

---

## Sampling Rate, ODR, and Why It Matters

### What Is ODR?

**ODR** stands for **Output Data Rate** -- the number of sensor readings the IMU produces
per second. The ICM-42688-P supports ODR values from 1.5625 Hz up to 32 kHz.

### Choosing the Right ODR

| Application | Recommended ODR | Reason |
|-------------|----------------|--------|
| Gesture recognition | 100-200 Hz | Hand movements are typically 1-10 Hz; Nyquist requires 2x minimum |
| Activity classification | 50-100 Hz | Walking/running cadence is 1-4 Hz |
| Vibration analysis | 1,000-8,000 Hz | Machine vibrations can exceed 1 kHz |
| Orientation tracking | 100-500 Hz | Smooth updates with manageable data rate |

### Nyquist Theorem (Simplified)

To faithfully capture a signal, you must sample at **at least twice** the highest
frequency of interest. If a gesture contains motion components up to 10 Hz, you need
at least 20 Hz sampling. In practice, 5-10x oversampling gives much better results.

**SenseCore default: 200 Hz** -- This captures gesture dynamics up to 100 Hz, which is
more than sufficient for human hand movements.

### Data Rate Calculation

At 200 Hz with 6 axes (3 accel + 3 gyro), each as a 16-bit integer:

```
  200 samples/sec x 6 axes x 2 bytes = 2,400 bytes/sec = 2.3 KB/sec
```

This is very manageable for the ESP32-S3 and leaves plenty of bandwidth for ML inference.

---

## Visualizing Data with Arduino Serial Plotter

The fastest way to understand IMU data is to see it plotted in real time.

### Setup

1. Open Arduino IDE 2.x.
2. Go to **Tools > Board** and select **ESP32S3 Dev Module**.
3. Go to **Tools > Port** and select the SenseCore COM port.
4. Upload the streaming sketch (below).
5. Open **Tools > Serial Plotter** (not Serial Monitor).

### What You Will See

```
  Serial Plotter Output (sketch of what the plot looks like):

  +1.5g  |              *                              *
         |           *     *                        *     *
  +1.0g  | * * * * *         * *               * *         * *
         |                      *           *
  +0.5g  |                        *       *
         |                          *   *
   0.0g  |                            *
         |
  -0.5g  |
         +----------------------------------------------------> time
           |---- wave gesture ----| |---- wave gesture ----|

  Legend: * = Accel X channel
```

Each axis is plotted as a separate colored line. Move SenseCore and watch the lines
respond in real time. You will quickly develop intuition for how different motions
produce different data patterns.

---

## Code Example: Stream Raw IMU Data

The following Arduino sketch streams all six IMU axes to the Serial port in a format
compatible with both the Serial Plotter and the Edge Impulse Data Forwarder.

```cpp
/*
 * SenseCore - Raw IMU Data Streaming
 *
 * Streams accelerometer and gyroscope data at 200 Hz.
 * Compatible with Arduino Serial Plotter and Edge Impulse Data Forwarder.
 *
 * Board: ESP32S3 Dev Module
 * Upload Speed: 921600
 */

#include <SPI.h>

// --- Pin Definitions ---
#define IMU_CS    16
#define IMU_INT1  15
#define SPI_SCK   17
#define SPI_MOSI  18
#define SPI_MISO  19

// --- ICM-42688-P Register Addresses ---
#define REG_WHO_AM_I      0x75
#define REG_PWR_MGMT0     0x4E
#define REG_ACCEL_CONFIG0  0x50
#define REG_GYRO_CONFIG0   0x4F
#define REG_ACCEL_DATA_X1  0x1F
#define REG_GYRO_DATA_X1   0x25

// --- ICM-42688-P Constants ---
#define ICM42688_WHO_AM_I_VALUE  0x47
#define ACCEL_SENSITIVITY_4G     8192.0f   // LSB/g at +/-4g
#define GYRO_SENSITIVITY_500DPS  65.5f     // LSB/dps at +/-500 dps

// --- Timing ---
#define SAMPLE_RATE_HZ  200
#define SAMPLE_PERIOD_US (1000000 / SAMPLE_RATE_HZ)

SPIClass imuSPI(HSPI);
unsigned long lastSampleTime = 0;

// --- SPI Helper Functions ---
uint8_t imu_read_reg(uint8_t reg) {
    uint8_t val;
    digitalWrite(IMU_CS, LOW);
    imuSPI.transfer(reg | 0x80);   // Set read bit
    val = imuSPI.transfer(0x00);
    digitalWrite(IMU_CS, HIGH);
    return val;
}

void imu_write_reg(uint8_t reg, uint8_t val) {
    digitalWrite(IMU_CS, LOW);
    imuSPI.transfer(reg & 0x7F);   // Clear read bit
    imuSPI.transfer(val);
    digitalWrite(IMU_CS, HIGH);
}

void imu_read_burst(uint8_t reg, uint8_t *buf, uint8_t len) {
    digitalWrite(IMU_CS, LOW);
    imuSPI.transfer(reg | 0x80);
    for (uint8_t i = 0; i < len; i++) {
        buf[i] = imuSPI.transfer(0x00);
    }
    digitalWrite(IMU_CS, HIGH);
}

void setup() {
    Serial.begin(115200);
    while (!Serial) { delay(10); }

    // Initialize SPI
    pinMode(IMU_CS, OUTPUT);
    digitalWrite(IMU_CS, HIGH);
    imuSPI.begin(SPI_SCK, SPI_MISO, SPI_MOSI, IMU_CS);
    imuSPI.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE0));

    // Verify IMU identity
    uint8_t whoami = imu_read_reg(REG_WHO_AM_I);
    if (whoami != ICM42688_WHO_AM_I_VALUE) {
        Serial.printf("ERROR: WHO_AM_I = 0x%02X (expected 0x47)\n", whoami);
        while (1) { delay(1000); }
    }
    Serial.println("ICM-42688-P detected.");

    // Configure: Accel +/-4g at 200Hz, Gyro +/-500dps at 200Hz
    imu_write_reg(REG_ACCEL_CONFIG0, 0x49);  // +/-4g, 200 Hz ODR
    imu_write_reg(REG_GYRO_CONFIG0, 0x49);   // +/-500 dps, 200 Hz ODR

    // Power on: Accel Low-Noise, Gyro Low-Noise
    imu_write_reg(REG_PWR_MGMT0, 0x0F);
    delay(50);  // Wait for sensors to stabilize

    Serial.println("Streaming at 200 Hz. Format: aX,aY,aZ,gX,gY,gZ");
    lastSampleTime = micros();
}

void loop() {
    unsigned long now = micros();
    if (now - lastSampleTime < SAMPLE_PERIOD_US) {
        return;  // Not time yet
    }
    lastSampleTime += SAMPLE_PERIOD_US;

    // Read 12 bytes: 6 bytes accel (XYZ) + 6 bytes gyro (XYZ)
    uint8_t buf[12];
    imu_read_burst(REG_ACCEL_DATA_X1, buf, 6);

    uint8_t gbuf[6];
    imu_read_burst(REG_GYRO_DATA_X1, gbuf, 6);

    // Convert to signed 16-bit integers
    int16_t ax = (int16_t)(buf[0] << 8 | buf[1]);
    int16_t ay = (int16_t)(buf[2] << 8 | buf[3]);
    int16_t az = (int16_t)(buf[4] << 8 | buf[5]);
    int16_t gx = (int16_t)(gbuf[0] << 8 | gbuf[1]);
    int16_t gy = (int16_t)(gbuf[2] << 8 | gbuf[3]);
    int16_t gz = (int16_t)(gbuf[4] << 8 | gbuf[5]);

    // Scale to physical units
    float accel_x = ax / ACCEL_SENSITIVITY_4G;
    float accel_y = ay / ACCEL_SENSITIVITY_4G;
    float accel_z = az / ACCEL_SENSITIVITY_4G;
    float gyro_x  = gx / GYRO_SENSITIVITY_500DPS;
    float gyro_y  = gy / GYRO_SENSITIVITY_500DPS;
    float gyro_z  = gz / GYRO_SENSITIVITY_500DPS;

    // Print CSV format (compatible with Serial Plotter)
    Serial.printf("%.3f,%.3f,%.3f,%.1f,%.1f,%.1f\n",
                  accel_x, accel_y, accel_z,
                  gyro_x, gyro_y, gyro_z);
}
```

### Expected Output

```
0.012,-0.031,1.003,0.5,-0.3,0.1
0.015,-0.028,0.998,0.4,-0.2,0.2
0.010,-0.033,1.005,0.6,-0.1,0.0
...
```

The first three columns are accelerometer readings in g, and the last three are gyroscope
readings in degrees per second. When the board is still, accel Z hovers near 1.0g and
all gyro values hover near 0.

---

## Feature Extraction Concepts

Raw IMU data is a continuous stream of numbers. To feed it into a machine learning model,
we need to extract **features** from fixed-length windows of data.

### Windowing

A **window** is a fixed-length slice of the data stream. For gesture recognition on
SenseCore, we use:

- **Window size:** 1.0 second (200 samples at 200 Hz)
- **Window shift:** 200 ms (40 samples)

```
  Data stream: ==========================================>
                                                     time
  Window 1:    [=======]
  Window 2:       [=======]          (200 ms shift)
  Window 3:          [=======]
  Window 4:             [=======]

  Each window contains 200 samples x 6 axes = 1,200 values
```

The overlap (window size minus shift) ensures we do not miss a gesture that starts
between window boundaries.

### Statistical Features

For each window, we can compute statistics that summarize the motion:

| Feature | Description | Why useful |
|---------|-------------|-----------|
| Mean | Average value | Detects sustained tilt or drift |
| Standard deviation | Spread of values | Measures motion intensity |
| Min / Max | Extremes | Captures peak forces |
| RMS | Root mean square | Energy measure |
| Zero-crossing rate | How often signal crosses zero | Distinguishes oscillating from sustained motion |
| Peak count | Number of local maxima | Captures repetitive motion frequency |

### Spectral Features (Frequency Domain)

The **Fast Fourier Transform (FFT)** converts a time-domain signal into its frequency
components. This reveals the dominant frequencies of a motion:

```
  Time Domain:                 Frequency Domain (after FFT):
  Amplitude                    Power
    ^                            ^
    |  /\  /\  /\               |     *
    | /  \/  \/  \              |    * *
    |/              \           |   *   *
    +---------> time            +---------> frequency
                                      ^
                                    3 Hz
  A wave gesture at ~3 Hz        Peak at 3 Hz clearly visible
```

Spectral features are particularly powerful for motion classification because:

1. They are **translation-invariant** -- the same gesture at different absolute positions
   produces the same frequency content.
2. They naturally separate **fast** motions (punch: high-frequency) from **slow** motions
   (wave: lower frequency).
3. They compress the data: a 200-sample window becomes a compact set of frequency bins.

Edge Impulse's Spectral Analysis block computes these features automatically.

---

## Why Raw Data Is Not Directly Useful for ML

You might wonder: why not feed 1,200 raw values directly into a neural network?

1. **Too many inputs.** A 1,200-input neural network requires many more parameters,
   making it too large for the ESP32-S3's constrained memory.
2. **No temporal invariance.** A gesture performed 100 ms earlier or later produces
   completely different raw values but represents the same gesture.
3. **Noise sensitivity.** Raw data includes sensor noise and gravity offset that obscure
   the meaningful signal.
4. **Poor generalization.** A model trained on raw data memorizes specific waveform
   shapes rather than learning the underlying motion characteristics.

Feature extraction solves all of these problems by transforming raw data into a compact,
meaningful, noise-resistant representation.

---

## Exercise: Record and Observe Patterns

### Goal

Develop intuition for how different motions appear in IMU data.

### Instructions

1. Upload the streaming sketch from above to SenseCore.
2. Open the Arduino Serial Plotter at 115200 baud.
3. Perform each motion below for 5 seconds and observe the plots.

### Motions to Try

| Motion | What to look for |
|--------|-----------------|
| **Still on desk** | All lines flat; accel Z near 1g |
| **Slow tilt left-right** | Accel X oscillates smoothly, Z decreases slightly |
| **Fast shake** | Accel X shows rapid, high-amplitude oscillation |
| **Single punch forward** | Sharp spike in accel Y, then return to baseline |
| **Circle in air** | Sinusoidal patterns in accel X and Y, ~90 deg out of phase |
| **Walking (in pocket)** | Periodic spikes in accel Z at step frequency (~2 Hz) |
| **Tap on desk** | Brief, sharp spike in accel Z; gyro relatively quiet |

### Questions to Consider

1. Can you visually distinguish a wave from a circle by looking at the plots?
2. Which axes carry the most information for each gesture?
3. How consistent are repeated performances of the same gesture?
4. What happens to the gyroscope channels during pure linear motion (like a punch)?
5. What is the approximate frequency of a wave gesture? A walking stride?

### Saving Data for Later Analysis

To save the serial output to a CSV file for later analysis in Python or Excel:

```bash
# Linux / macOS
cat /dev/ttyACM0 > imu_data.csv

# Windows (PowerShell)
# Use PuTTY with logging enabled, or:
# In Arduino IDE, copy from Serial Monitor and paste into a text file.
```

You can then load the CSV in Python:

```python
import pandas as pd
import matplotlib.pyplot as plt

df = pd.read_csv("imu_data.csv",
                 header=None,
                 names=["aX", "aY", "aZ", "gX", "gY", "gZ"])

# Plot accelerometer data
fig, axes = plt.subplots(2, 1, figsize=(12, 8), sharex=True)

axes[0].plot(df[["aX", "aY", "aZ"]])
axes[0].set_ylabel("Acceleration (g)")
axes[0].legend(["X", "Y", "Z"])
axes[0].set_title("Accelerometer")

axes[1].plot(df[["gX", "gY", "gZ"]])
axes[1].set_ylabel("Angular Velocity (dps)")
axes[1].legend(["X", "Y", "Z"])
axes[1].set_title("Gyroscope")

plt.xlabel("Sample Index")
plt.tight_layout()
plt.savefig("imu_plot.png", dpi=150)
plt.show()
```

---

## Summary

| Concept | Key Takeaway |
|---------|-------------|
| Accelerometer | Measures linear acceleration including gravity (+/-4g default) |
| Gyroscope | Measures angular velocity (+/-500 dps default) |
| Coordinate system | X=right, Y=up (USB), Z=out of board |
| ODR | 200 Hz default -- captures gestures up to 100 Hz |
| Windowing | 1s windows with 200ms overlap for continuous classification |
| Feature extraction | Statistical and spectral features compress raw data |
| Spectral analysis | FFT reveals dominant motion frequencies |

**Next:** [Part 2 -- Collecting Training Data](Part2_Collecting_Training_Data.md)

---

*SenseCore Documentation -- TinyML Pipeline, Part 1*
