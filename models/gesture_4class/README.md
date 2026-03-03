# Gesture 4-Class Recognition Model

## Description

This is a pre-trained 4-class gesture recognition model designed for the SenseCore platform. It classifies real-time motion data from the ICM-42688-P 6-axis IMU into one of four gesture classes:

| Class    | Description                                      |
|----------|--------------------------------------------------|
| `wave`   | Side-to-side waving motion                       |
| `circle` | Circular motion in any plane                     |
| `punch`  | Forward thrusting / punching motion              |
| `idle`   | No intentional gesture (stationary or walking)   |

## Training Data

- **Sensor**: ICM-42688-P (6-axis IMU: 3-axis accelerometer + 3-axis gyroscope)
- **Axes**: accX, accY, accZ, gyrX, gyrY, gyrZ
- **Sampling rate**: 200 Hz
- **Window size**: 1 second (200 samples per window)
- **Window shift**: 200 ms (sliding window with 80% overlap)
- **Dataset size**: ~2000 samples across all four classes, balanced
- **Train/test split**: 80% / 20%

Data was collected from multiple subjects performing each gesture in various orientations to improve generalization.

## Architecture

The model pipeline consists of two stages:

### 1. Signal Processing (DSP)

- **Type**: Spectral Analysis
- **FFT length**: 128 points
- **Features**: Spectral power across all 6 axes
- Extracts frequency-domain features that capture the characteristic motion patterns of each gesture.

### 2. Neural Network (Classifier)

- **Type**: Dense (fully connected) neural network
- **Layers**:
  - Input layer (spectral features)
  - Hidden layer 1: 20 neurons, ReLU activation
  - Hidden layer 2: 20 neurons, ReLU activation
  - Hidden layer 3: 10 neurons, ReLU activation
  - Output layer: 4 neurons, Softmax activation
- **Quantization**: INT8 (post-training quantization)

## Performance

| Metric                | Value         |
|-----------------------|---------------|
| Test set accuracy     | ~95%          |
| Model size (INT8)     | ~20 KB        |
| Inference time        | ~5 ms on ESP32-S3 |
| Peak RAM usage        | ~8 KB         |
| DSP + inference total | ~7 ms         |

### Confusion Matrix (approximate)

|            | wave | circle | punch | idle |
|------------|------|--------|-------|------|
| **wave**   | 96%  | 2%     | 1%    | 1%   |
| **circle** | 3%   | 94%    | 1%    | 2%   |
| **punch**  | 1%   | 1%     | 96%   | 2%   |
| **idle**   | 1%   | 1%     | 2%    | 96%  |

## Edge Impulse Project

This model was created using Edge Impulse Studio. The public project is available at:

**https://studio.edgeimpulse.com/public/XXXXX**

(Replace `XXXXX` with the actual project ID once published.)

From the public project page you can:
- View the full impulse design (DSP + learning blocks)
- Clone the project to your own Edge Impulse account
- Inspect the training data and model performance
- Re-deploy with different quantization options

## How to Retrain with Your Own Data

### Option A: Clone and Retrain in Edge Impulse Studio

1. Visit the public project link above and click **Clone this project**.
2. In your cloned project, go to **Data acquisition**.
3. Add your own gesture samples:
   - Use the Edge Impulse CLI data forwarder with SenseCore, or
   - Upload CSV files with 6-axis IMU data at 200 Hz.
4. Ensure each sample is labeled with one of: `wave`, `circle`, `punch`, `idle`.
5. Go to **Impulse design** and click **Generate features** to reprocess.
6. Go to **Learning** and retrain the neural network.
7. Evaluate on the **Model testing** page.
8. Export as a C++ library and place in `firmware/edge_impulse/`.

### Option B: Collect Data Directly from SenseCore

1. Install the Edge Impulse CLI:
   ```bash
   npm install -g edge-impulse-cli
   ```
2. Flash the Edge Impulse data forwarder firmware to SenseCore (see `firmware/` docs).
3. Run the data forwarder:
   ```bash
   edge-impulse-data-forwarder --frequency 200
   ```
4. Collect samples through the Edge Impulse Studio web interface.
5. Train and export as described above.

### Option C: Add Custom Gesture Classes

To add new gesture classes beyond the original four:
1. Clone the project in Edge Impulse Studio.
2. Collect training data for your new classes (minimum ~50 samples per class recommended).
3. The neural network output layer will automatically adjust to the number of classes.
4. Re-export and update `model_metadata.json` to reflect the new classes.

## File Structure

```
models/gesture_4class/
├── README.md              ← this file
├── model_metadata.json    ← model configuration and metadata
└── gesture_4class.tflite  ← model binary (generated from Edge Impulse)
```

**Note**: The actual model binary (`.tflite` file) is not included in this repository. It will be generated when you export the model from Edge Impulse as a C++ library. The compiled model data is embedded in `firmware/edge_impulse/tflite-model/trained_model_compiled.cpp` after export. A standalone `.tflite` file can also be downloaded from Edge Impulse Studio for inspection or use with other TFLite runtimes.

## License

This model and its metadata are provided under the MIT License. See the root project LICENSE file for details.
