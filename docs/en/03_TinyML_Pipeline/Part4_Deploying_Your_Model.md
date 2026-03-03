# Part 4: Deploying Your Model

Your model is trained and tested. Now it is time to deploy it to SenseCore so it can
run inference in real time on the device itself. This guide covers both the ESP-IDF and
Arduino deployment paths.

---

## Table of Contents

1. [Export from Edge Impulse](#export-from-edge-impulse)
2. [Download and Extract the Library](#download-and-extract-the-library)
3. [ESP-IDF Integration](#esp-idf-integration)
4. [Build and Flash](#build-and-flash)
5. [Test Inference on Device](#test-inference-on-device)
6. [Read Confidence Scores on Serial Monitor](#read-confidence-scores-on-serial-monitor)
7. [Arduino Path](#arduino-path)
8. [Troubleshooting](#troubleshooting)

---

## Export from Edge Impulse

### Step-by-Step Export

1. In your Edge Impulse project, click **Deployment** in the left sidebar.
2. In the search box, type **C++ library**.
3. Select **C++ library**.
4. Under **Select optimizations**:
   - Enable **EON Compiler** (recommended -- generates optimized C++ without TFLite
     runtime).
   - Set **Quantization** to **Unoptimized (float32)** for maximum accuracy, or
     **int8** for smallest size.
5. Click **Build**.
6. The library will be compiled and downloaded as a `.zip` file.

```
  Edge Impulse Deployment
  +------------------------------------------+
  | Search: [C++ library        ]            |
  |                                           |
  | [x] C++ library                           |
  |                                           |
  | Optimizations:                            |
  |   [x] Enable EON Compiler                |
  |   Quantization: [Unoptimized (float32)] v|
  |                                           |
  |   Model size:    5.2 KB                   |
  |   Peak RAM:      3.8 KB                   |
  |   Inference time: ~9 ms (estimated)       |
  |                                           |
  |              [ Build ]                    |
  +------------------------------------------+
```

### What the EON Compiler Does

The EON (Embedded Optimized Neural) Compiler generates standalone C++ code instead of a
TensorFlow Lite model file. Benefits:

| Feature | TFLite Micro | EON Compiler |
|---------|-------------|-------------|
| Runtime overhead | ~70 KB Flash | 0 KB (no runtime) |
| Inference speed | Baseline | Up to 35% faster |
| RAM usage | Higher (interpreter) | Lower (direct code) |
| Portability | Any TFLite target | C++ only |
| Debugging | Opaque runtime | Readable generated code |

For SenseCore, the EON Compiler is recommended.

---

## Download and Extract the Library

1. The downloaded file will be named something like:
   `ei-sensecore-gesture-recognition-arduino-1.0.1.zip`

2. Extract the zip file to a temporary location.

3. Examine the directory structure:

```
ei-sensecore-gesture-recognition/
  ├── src/
  │   ├── edge-impulse-sdk/       # Core SDK files
  │   ├── model-parameters/       # Model configuration
  │   │   ├── model_metadata.h    # Input/output dimensions
  │   │   └── model_variables.h   # Trained weights
  │   ├── tflite-model/           # (if not using EON)
  │   └── ei_classifier_porting.h # Platform abstraction
  ├── examples/
  │   └── static_buffer/
  │       └── static_buffer.ino   # Arduino example
  └── library.properties          # Arduino library metadata
```

---

## ESP-IDF Integration

This section covers integrating the Edge Impulse library into the SenseCore ESP-IDF
firmware.

### Copy the Library

```bash
# From the extracted library directory:
cp -r src/* firmware/main/edge_impulse/models/

# The resulting structure should be:
# firmware/
#   ├── main/
#   │   ├── edge_impulse/
#   │   │   ├── models/
#   │   │   │   ├── edge-impulse-sdk/
#   │   │   │   ├── model-parameters/
#   │   │   │   └── tflite-model/  (or eon/ if using EON)
#   │   │   ├── ei_inference.h
#   │   │   └── ei_inference.c
#   │   ├── drivers/
#   │   ├── app_main.c
#   │   └── CMakeLists.txt
```

### Update CMakeLists.txt

Edit `firmware/main/CMakeLists.txt` to include the Edge Impulse source files:

```cmake
# firmware/main/CMakeLists.txt

# Collect Edge Impulse SDK sources
file(GLOB_RECURSE EI_SDK_SOURCES
    "edge_impulse/models/edge-impulse-sdk/classifier/*.cpp"
    "edge_impulse/models/edge-impulse-sdk/dsp/*.cpp"
    "edge_impulse/models/edge-impulse-sdk/porting/espressif/ESP-NN/*.c"
    "edge_impulse/models/edge-impulse-sdk/CMSIS/NN/Source/*.c"
)

# If using EON Compiler:
file(GLOB_RECURSE EI_MODEL_SOURCES
    "edge_impulse/models/tflite-model/*.cpp"
)

set(COMPONENT_SRCS
    "app_main.c"
    "drivers/icm42688.c"
    "drivers/ws2812.c"
    "edge_impulse/ei_inference.c"
    ${EI_SDK_SOURCES}
    ${EI_MODEL_SOURCES}
)

set(COMPONENT_ADD_INCLUDEDIRS
    "."
    "drivers"
    "edge_impulse"
    "edge_impulse/models"
    "edge_impulse/models/edge-impulse-sdk"
    "edge_impulse/models/model-parameters"
    "edge_impulse/models/edge-impulse-sdk/classifier"
    "edge_impulse/models/edge-impulse-sdk/dsp"
)

register_component()

# Required for C++ sources in Edge Impulse SDK
set_source_files_properties(${EI_SDK_SOURCES} ${EI_MODEL_SOURCES}
    PROPERTIES COMPILE_FLAGS "-std=gnu++17 -fno-rtti -fno-exceptions"
)
```

### Update sdkconfig

Ensure the following options are set in `sdkconfig` (or via `idf.py menuconfig`):

```
# Enable C++ exceptions support (required by some EI SDK parts)
CONFIG_COMPILER_CXX_EXCEPTIONS=y

# Increase main task stack size (inference needs more stack)
CONFIG_ESP_MAIN_TASK_STACK_SIZE=16384

# Enable PSRAM (model data can be placed in PSRAM)
CONFIG_ESP32S3_SPIRAM_SUPPORT=y
CONFIG_SPIRAM_MODE_OCT=y
CONFIG_SPIRAM_SPEED_80M=y
```

### Integrate into Application Code

In your main application, use the Edge Impulse inference API:

```c
// firmware/main/app_main.c

#include "ei_inference.h"
#include "drivers/icm42688.h"
#include "drivers/ws2812.h"

#define SAMPLE_BUFFER_SIZE  (200 * 6)  // 1s at 200Hz, 6 axes

static float sample_buffer[SAMPLE_BUFFER_SIZE];
static int sample_index = 0;

void inference_task(void *pvParameters) {
    ei_inference_init();

    while (1) {
        // Collect 1 second of IMU data
        for (int i = 0; i < 200; i++) {
            float ax, ay, az, gx, gy, gz;
            icm42688_read_scaled(&ax, &ay, &az, &gx, &gy, &gz);

            sample_buffer[i * 6 + 0] = ax;
            sample_buffer[i * 6 + 1] = ay;
            sample_buffer[i * 6 + 2] = az;
            sample_buffer[i * 6 + 3] = gx;
            sample_buffer[i * 6 + 4] = gy;
            sample_buffer[i * 6 + 5] = gz;

            vTaskDelay(pdMS_TO_TICKS(5));  // 200 Hz
        }

        // Run inference
        ei_result_t result;
        ei_run_inference(sample_buffer, SAMPLE_BUFFER_SIZE, &result);

        // Act on result
        printf("Prediction: %s (%.2f)\n", result.label, result.confidence);

        if (result.confidence > 0.70f) {
            if (strcmp(result.label, "wave") == 0) {
                ws2812_flash(0, 255, 0, 500);   // Green
            } else if (strcmp(result.label, "circle") == 0) {
                ws2812_flash(128, 0, 255, 500);  // Purple
            } else if (strcmp(result.label, "punch") == 0) {
                ws2812_flash(255, 0, 0, 500);    // Red
            }
        }

        // Shift window by 200ms (collect 40 new samples next iteration)
        // For simplicity, this example re-collects the full window
    }
}
```

---

## Build and Flash

### Build the Firmware

```bash
cd firmware
idf.py set-target esp32s3
idf.py build
```

Expected output (final lines):

```
[954/954] Generating binary image from built executable
esptool.py v4.x
Merged 2 ELF sections
Generated firmware/build/sensecore.bin (binary image)

Project build complete. To flash, run:
  idf.py flash
```

### Flash to SenseCore

Connect SenseCore via USB-C, then:

```bash
idf.py flash -p COM5    # Windows (replace COM5 with your port)
idf.py flash -p /dev/ttyACM0  # Linux
idf.py flash -p /dev/cu.usbmodem14101  # macOS
```

### Monitor Output

```bash
idf.py monitor -p COM5
```

Or combine flash and monitor:

```bash
idf.py flash monitor -p COM5
```

Press `Ctrl+]` to exit the monitor.

---

## Test Inference on Device

After flashing, SenseCore will:

1. Boot and display the startup banner.
2. Initialize the ICM-42688-P.
3. Load the Edge Impulse model.
4. Begin continuous inference.

### Verify Model Loading

The startup banner should show your model name:

```
=================================
  SenseCore v1.0.0
  ESP32-S3 N16R8
  ICM-42688-P OK
  Model: gesture_4class (EI)
  Classes: wave, circle, punch, idle
  Window: 1000ms, Shift: 200ms
=================================
```

### Perform Test Gestures

Try each of the four gestures and verify:

| Gesture | Expected LED | Expected Serial Output |
|---------|-------------|----------------------|
| Wave | Green flash | `Prediction: wave (0.92)` |
| Circle | Purple flash | `Prediction: circle (0.88)` |
| Punch | Red flash | `Prediction: punch (0.95)` |
| Idle | Blue breathing | `Prediction: idle (0.91)` |

---

## Read Confidence Scores on Serial Monitor

The serial output provides detailed inference results every 200 ms:

```
[SenseCore] Inference #1247 (9.2 ms)
----------------------------------------------------
  wave:   0.03  #
  circle: 0.02  #
  punch:  0.92  ########################################
  idle:   0.03  #
----------------------------------------------------
  Prediction: punch (confidence: 0.92)
  Action: LED_RED_FLASH

[SenseCore] Inference #1248 (8.8 ms)
----------------------------------------------------
  wave:   0.05  ##
  circle: 0.04  ##
  punch:  0.04  ##
  idle:   0.87  ####################################
----------------------------------------------------
  Prediction: idle (confidence: 0.87)
  Action: LED_BREATHE_BLUE
```

### Understanding the Output

- **Inference number:** Sequential counter since boot.
- **Inference time:** Total time for feature extraction + NN inference.
- **Bar graph:** Visual representation of confidence per class.
- **Prediction:** Class with the highest confidence.
- **Action:** What the firmware does in response.

### Confidence Threshold

The default confidence threshold is **0.70** (70%). Predictions below this threshold are
ignored (treated as "uncertain"). You can adjust this in the firmware:

```c
// In firmware/main/Kconfig or as a #define
#define EI_CONFIDENCE_THRESHOLD  0.70f
```

Lower thresholds make the system more responsive but increase false positives. Higher
thresholds reduce false positives but may miss some gestures.

---

## Arduino Path

If you prefer the Arduino IDE over ESP-IDF, integration is simpler.

### Install the Library

1. In Arduino IDE, go to **Sketch > Include Library > Add .ZIP Library**.
2. Select the downloaded Edge Impulse `.zip` file.
3. The library is now available.

### Minimal Arduino Sketch

```cpp
/*
 * SenseCore - Edge Impulse Gesture Inference (Arduino)
 *
 * Board: ESP32S3 Dev Module
 * PSRAM: OPI PSRAM
 * Flash: QIO 16MB
 */

#include <SenseCore_Gesture_inferencing.h>
#include <SPI.h>

// Pin definitions
#define IMU_CS   16
#define IMU_SCK  17
#define IMU_MOSI 18
#define IMU_MISO 19
#define LED_PIN  48

// Inference buffer
static float buffer[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
static int buffer_ix = 0;

// Forward declarations
void imu_init();
void imu_read(float *ax, float *ay, float *az, float *gx, float *gy, float *gz);

void setup() {
    Serial.begin(115200);
    while (!Serial) { delay(10); }

    Serial.println("SenseCore Gesture Recognition (Arduino)");
    imu_init();
    Serial.println("Ready. Perform gestures!");
}

void loop() {
    // Fill the buffer with 1 second of data
    float ax, ay, az, gx, gy, gz;
    imu_read(&ax, &ay, &az, &gx, &gy, &gz);

    buffer[buffer_ix++] = ax;
    buffer[buffer_ix++] = ay;
    buffer[buffer_ix++] = az;
    buffer[buffer_ix++] = gx;
    buffer[buffer_ix++] = gy;
    buffer[buffer_ix++] = gz;

    if (buffer_ix >= EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE) {
        buffer_ix = 0;

        // Create signal from buffer
        signal_t signal;
        int err = numpy::signal_from_buffer(buffer,
                    EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE, &signal);
        if (err != 0) {
            Serial.printf("Signal error: %d\n", err);
            return;
        }

        // Run inference
        ei_impulse_result_t result = { 0 };
        err = run_classifier(&signal, &result, false);
        if (err != EI_IMPULSE_OK) {
            Serial.printf("Inference error: %d\n", err);
            return;
        }

        // Print results
        Serial.printf("Inference (%.1f ms): ", result.timing.classification);
        for (size_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
            Serial.printf("%s: %.3f  ",
                         result.classification[i].label,
                         result.classification[i].value);
        }
        Serial.println();

        // Find best prediction
        float max_val = 0;
        int max_ix = 0;
        for (size_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
            if (result.classification[i].value > max_val) {
                max_val = result.classification[i].value;
                max_ix = i;
            }
        }

        if (max_val > 0.70f) {
            Serial.printf(">> %s (%.0f%%)\n",
                         result.classification[max_ix].label,
                         max_val * 100);
        }
    }

    delayMicroseconds(5000);  // 200 Hz sampling
}
```

### Arduino Board Settings

| Setting | Value |
|---------|-------|
| Board | ESP32S3 Dev Module |
| USB CDC On Boot | Enabled |
| Flash Size | 16MB (128Mb) |
| PSRAM | OPI PSRAM |
| Partition Scheme | 16M Flash (3MB APP) |
| Upload Speed | 921600 |

---

## Troubleshooting

### Model Too Large

**Symptom:** Build fails with "region `iram0_0_seg' overflowed" or similar memory error.

**Fixes:**
1. Enable **int8 quantization** in Edge Impulse Deployment (reduces model size ~4x).
2. Reduce the number of neurons (try 2x Dense(10)).
3. Enable the **EON Compiler** if not already enabled.
4. Move model data to PSRAM by adding `EXT_RAM_BSS_ATTR` attribute.

### Low Accuracy on Device

**Symptom:** Model works well in Edge Impulse testing but poorly on the device.

**Fixes:**
1. Verify the IMU ODR matches the training frequency (200 Hz).
2. Check that the axis order matches: aX, aY, aZ, gX, gY, gZ.
3. Ensure the IMU range settings match training (accel +/-4g, gyro +/-500 dps).
4. Hold the board in the same orientation as during data collection.
5. Check for firmware timing issues (print actual sample rate to verify 200 Hz).

### Inference Too Slow

**Symptom:** Inference takes longer than the window shift (>200 ms).

**Fixes:**
1. Enable the **EON Compiler** (up to 35% faster than TFLite).
2. Increase the ESP32-S3 CPU clock to 240 MHz.
3. Use **int8 quantization** (integer math is faster than float on ESP32-S3).
4. Reduce model complexity (fewer neurons or layers).
5. Increase the window shift (e.g., 500 ms instead of 200 ms).

### Build Errors

| Error | Fix |
|-------|-----|
| `fatal error: edge-impulse-sdk/...` | Check include paths in CMakeLists.txt |
| `undefined reference to ei_...` | Ensure all .cpp files are included in COMPONENT_SRCS |
| `multiple definition of ...` | Remove duplicate source files (check GLOB patterns) |
| `error: 'ei_impulse_result_t' not found` | Include the correct header: `#include <SenseCore_Gesture_inferencing.h>` |

---

## Summary

| Path | Steps |
|------|-------|
| **ESP-IDF** | Export C++ library > Copy to firmware > Update CMakeLists.txt > `idf.py build` > `idf.py flash` |
| **Arduino** | Export C++ library > Add .ZIP Library > Include header > Upload sketch |

Both paths result in the same inference performance. Choose ESP-IDF for production
firmware with full control, or Arduino for quick prototyping.

**Next:** [Part 5 -- Building Real Applications](Part5_Building_Real_Applications.md)

---

*SenseCore Documentation -- TinyML Pipeline, Part 4*
