# Edge Impulse Integration for SenseCore

## Overview

SenseCore integrates with [Edge Impulse](https://edgeimpulse.com/) to provide on-device machine learning inference for gesture recognition, keyword detection, environmental anomaly detection, sound classification, and other multi-sensor classification tasks. Edge Impulse handles the full ML pipeline -- data collection, signal processing, model training, and deployment -- and exports optimized C++ libraries that run directly on the ESP32-S3.

SenseCore v1.0 includes 4 sensor types that can feed Edge Impulse models:
- **ICM-42688-P IMU** — motion/gesture/vibration (6-axis accel + gyro)
- **MSM261DGT003 PDM mic** — audio/keyword/sound classification
- **BME280** — environmental anomaly detection (temp/humid/pressure)
- **VEML7700** — ambient light pattern detection

This directory contains the Edge Impulse SDK adapter code and serves as the destination for exported model libraries.

## Exporting a Model from Edge Impulse

1. Open your Edge Impulse project at [studio.edgeimpulse.com](https://studio.edgeimpulse.com/).
2. Navigate to **Deployment**.
3. Select **C++ library** as the deployment target.
4. Choose quantization:
   - **INT8 (recommended)** -- smallest model size, fastest inference, minimal accuracy loss.
   - **Float32** -- highest accuracy, larger model size, slower inference.
5. Click **Build** to download the `.zip` archive.
6. Extract the archive contents.

## Where to Place Model Files

After extracting the Edge Impulse C++ library archive, place the files into this directory following the structure below:

```
firmware/edge_impulse/
├── README.md                  ← this file
├── ei_classifier/             ← Edge Impulse inference SDK (from export)
│   ├── ei_classifier_porting.h
│   ├── ei_classifier_types.h
│   ├── ei_run_classifier.h
│   └── ...
├── model-parameters/          ← model configuration (from export)
│   ├── model_metadata.h
│   ├── model_variables.h
│   └── dsp_blocks.h
├── tflite-model/              ← TFLite model data (from export)
│   └── trained_model_compiled.cpp
└── edge-impulse-sdk/          ← core SDK (from export)
    ├── classifier/
    ├── dsp/
    ├── porting/
    └── tensorflow/
```

When you extract a new model export from Edge Impulse, it will overwrite the relevant subdirectories. Your custom integration code in `firmware/main/` should remain untouched.

## Build Instructions

### ESP-IDF (Recommended)

The Edge Impulse library is integrated as a component in the ESP-IDF build system.

```bash
# From the firmware/ directory
idf.py set-target esp32s3
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

The `CMakeLists.txt` in this directory registers the Edge Impulse sources as an ESP-IDF component. If you replace the model, simply rebuild:

```bash
idf.py fullclean
idf.py build
```

### Arduino IDE / PlatformIO

1. Copy the entire `edge_impulse/` directory into your Arduino project's `src/` folder.
2. Include the classifier header in your sketch:

   ```cpp
   #include "ei_run_classifier.h"
   ```

3. Compile and upload as usual. Ensure you have selected the **ESP32-S3** board target.

For PlatformIO, add the Edge Impulse sources to `lib_extra_dirs` in `platformio.ini`:

```ini
[env:esp32s3]
platform = espressif32
board = esp32-s3-devkitc-1
lib_extra_dirs = edge_impulse
```

## Supported Model Types

| Model Type            | Status      | Notes                                           |
|-----------------------|-------------|-------------------------------------------------|
| Classification (NN)   | Supported   | Dense and 1D-CNN architectures                  |
| Anomaly Detection     | Supported   | K-means and GMM-based                           |
| Audio Classification  | Supported   | Keyword detection, sound events via PDM mic     |
| Object Detection      | Not tested  | Requires camera input, not applicable to SenseCore |
| Regression            | Supported   | Continuous value output from sensor data        |
| Transfer Learning     | Limited     | High memory usage, may exceed ESP32-S3 limits   |

## Memory Requirements and Limitations on ESP32-S3

The ESP32-S3 provides:

- **512 KB SRAM** (internal)
- **Up to 8 MB PSRAM** (external, on SenseCore)
- **Up to 16 MB Flash** (on SenseCore)

### Typical Resource Usage

| Resource              | Gesture 4-class (INT8) | Upper Limit (recommended) |
|-----------------------|------------------------|---------------------------|
| Flash (model storage) | ~20 KB                 | < 1 MB                    |
| RAM (inference)       | ~8 KB peak             | < 100 KB                  |
| Inference time        | ~5 ms                  | < 100 ms                  |
| DSP processing        | ~2 ms                  | < 50 ms                   |

### Limitations

- **Model size**: Keep total model size under 1 MB for Flash storage. Larger models are possible but will compete with firmware, OTA partitions, and filesystem space.
- **RAM**: The ESP32-S3 has limited internal SRAM. Models requiring more than ~100 KB of working RAM should be avoided or restructured. PSRAM can be used but adds latency.
- **Floating point**: The ESP32-S3 has no hardware FPU for double-precision. INT8 quantized models are strongly recommended for best performance.
- **Real-time constraints**: If inference must run alongside BLE communication and sensor sampling, keep total inference + DSP time under 50 ms to maintain 200 Hz sensor throughput.
- **Stack size**: Edge Impulse inference can require significant stack space. The default FreeRTOS task stack of 4 KB is usually insufficient. Allocate at least **8 KB** for the inference task.

## Quick Start

After placing the exported Edge Impulse library in this directory:

```cpp
#include "edge-impulse-sdk/classifier/ei_run_classifier.h"

// Fill a signal buffer with raw sensor data
float features[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
// ... populate features from IMU, mic, BME280, or VEML7700 ...

signal_t signal;
numpy::signal_from_buffer(features, EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE, &signal);

ei_impulse_result_t result = { 0 };
EI_IMPULSE_ERROR err = run_classifier(&signal, &result, false);

if (err == EI_IMPULSE_OK) {
    for (size_t ix = 0; ix < EI_CLASSIFIER_LABEL_COUNT; ix++) {
        printf("%s: %.5f\n", result.classification[ix].label,
                             result.classification[ix].value);
    }
}
```

## Resources

- [Edge Impulse Documentation](https://docs.edgeimpulse.com/)
- [Edge Impulse C++ Library Deployment](https://docs.edgeimpulse.com/docs/run-inference/cpp-library)
- [ESP32 as Edge Impulse Target](https://docs.edgeimpulse.com/docs/edge-ai-hardware/mcu/espressif-esp32)
- [SenseCore Gesture Model (public project)](https://studio.edgeimpulse.com/public/XXXXX)
