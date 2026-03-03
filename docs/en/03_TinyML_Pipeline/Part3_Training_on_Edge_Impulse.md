# Part 3: Training on Edge Impulse

With your gesture data collected and reviewed, it is time to build and train a machine
learning model. This guide walks you through creating an Impulse, configuring signal
processing, training a neural network, and evaluating results.

---

## Table of Contents

1. [Create an Impulse](#create-an-impulse)
2. [Processing Block: Spectral Analysis](#processing-block-spectral-analysis)
3. [Learning Block: Neural Network Classifier](#learning-block-neural-network-classifier)
4. [Configure Spectral Analysis Parameters](#configure-spectral-analysis-parameters)
5. [Neural Network Architecture](#neural-network-architecture)
6. [Training the Model](#training-the-model)
7. [Evaluate: Confusion Matrix Walkthrough](#evaluate-confusion-matrix-walkthrough)
8. [Model Testing with Test Dataset](#model-testing-with-test-dataset)
9. [Model Size vs Accuracy Tradeoff](#model-size-vs-accuracy-tradeoff)
10. [On-Device Performance](#on-device-performance)

---

## Create an Impulse

An **Impulse** is Edge Impulse's term for the complete ML pipeline: input data
configuration, signal processing, and the learning algorithm.

### Navigate to Create Impulse

1. In your Edge Impulse project, click **Create impulse** in the left sidebar.
2. You will see three columns: Input, Processing, and Learning.

### Configure the Input Block

Set the following parameters in the **Time series data** input block:

| Parameter | Value | Explanation |
|-----------|-------|-------------|
| Window size | 1000 ms | Each inference window captures 1 second of data |
| Window increase | 200 ms | Windows overlap, sliding 200 ms between each inference |
| Frequency | 200 Hz | Matches SenseCore's configured ODR |
| Zero-pad data | Enabled | Pads shorter samples to the full window size |

```
  Impulse Pipeline:

  +------------------+     +-------------------+     +--------------------+
  | Time series data |---->| Spectral Analysis |---->| Neural Network     |
  |                  |     | (Processing)      |     | Classifier         |
  | 200 Hz           |     |                   |     | (Learning)         |
  | 1000 ms window   |     | Frequency domain  |     |                    |
  | 200 ms shift     |     | features          |     | wave / circle /    |
  | 6 axes           |     |                   |     | punch / idle       |
  +------------------+     +-------------------+     +--------------------+
```

### Add the Processing Block

1. Click **Add a processing block**.
2. Select **Spectral Analysis**.
3. This block will receive all 6 axes: aX, aY, aZ, gX, gY, gZ.

### Add the Learning Block

1. Click **Add a learning block**.
2. Select **Classification** (Keras).
3. Set the output classes: `wave`, `circle`, `punch`, `idle`.

### Save the Impulse

Click **Save Impulse**. The pipeline is now configured.

---

## Processing Block: Spectral Analysis

### Why Spectral Features Work for Motion

Spectral analysis converts time-domain IMU signals into frequency-domain features using
the FFT. This is particularly effective for motion classification because:

1. **Periodic motions have distinct frequencies.** A wave at 3 Hz produces a clear peak
   at 3 Hz; a faster shake produces a peak at a higher frequency.
2. **Feature compactness.** Instead of 200 raw samples per axis (1,200 total values),
   spectral analysis produces a fixed number of features regardless of window size.
3. **Noise reduction.** High-frequency sensor noise is separated from the meaningful
   motion signal.
4. **Invariance to phase.** Whether you start a wave from the left or right, the
   frequency content is the same.

### How It Works

For each axis and each window:

1. Apply a Hann window function (reduces spectral leakage).
2. Compute the FFT.
3. Calculate the power spectrum (magnitude squared).
4. Extract features from the spectrum: peak frequency, spectral power, spectral
   entropy, and edge frequencies.

```
  Raw IMU Window (1s)          Spectral Features
  +-------------------+        +------------------+
  | 200 samples x axis|  FFT   | Peak freq: 3.2 Hz|
  | ~~~~~\/\/\/~~~    | -----> | Spec power: 14.2 |
  |                   |        | Spec entropy: 0.7 |
  +-------------------+        | Edge 0.1: 2.8 Hz |
                               | Edge 0.5: 4.1 Hz |
                               | Edge 0.9: 6.3 Hz |
                               +------------------+
```

---

## Learning Block: Neural Network Classifier

The classifier is a **dense (fully connected) neural network** that maps the spectral
features to class probabilities. Dense networks work well for tabular feature data and
are small enough to run on microcontrollers.

---

## Configure Spectral Analysis Parameters

1. In the left sidebar, click **Spectral features** (under the processing block).
2. Configure these parameters:

| Parameter | Value | Notes |
|-----------|-------|-------|
| Scale axes | Enabled | Normalizes each axis to unit variance |
| Input type | Per axis | Processes each axis independently |
| Filter type | Low-pass | Attenuates high-frequency noise |
| Filter cutoff | 20 Hz | Gestures are well below 20 Hz |
| FFT length | 128 | Number of FFT points (next power of 2 below 200) |
| Noise floor | -52 dB | Spectral components below this are zeroed |
| Number of peaks | 3 | Extract the top 3 frequency peaks per axis |

3. Click **Generate features**.

### Feature Explorer

After generation, Edge Impulse shows a **Feature Explorer** -- a 2D or 3D visualization
of your features. Well-separated clusters indicate good class separability.

```
  Feature Explorer (idealized 2D projection):

       ^
  gY   |    ooo           xxx
  power|   ooooo         xxxxx
       |    ooo           xxx
       |
       |           +++
       |          +++++          ***
       |           +++          *****
       |                         ***
       +------------------------------->
                aX peak frequency

  o = wave    x = circle    + = punch    * = idle
```

If clusters overlap significantly, consider:
- Recording more data for the overlapping classes.
- Adjusting the spectral analysis parameters.
- Adding more distinct gestures (make them more different from each other).

### Total Feature Count

With 6 axes and the settings above, the spectral analysis block typically produces
**33-39 features** (the exact number depends on the specific sub-features enabled).
This is a manageable input size for a small neural network.

---

## Neural Network Architecture

1. In the left sidebar, click **Classifier** (under the learning block).
2. Configure the neural network architecture:

### Recommended Architecture

```
Input layer:    ~36 features (from Spectral Analysis)
                    |
Dense layer 1:  20 neurons, ReLU activation
                    |
Dropout:        0.25 (25% dropout for regularization)
                    |
Dense layer 2:  20 neurons, ReLU activation
                    |
Dropout:        0.25
                    |
Output layer:   4 neurons (wave, circle, punch, idle), Softmax
```

### Setting This Up in Edge Impulse

In the Neural network settings panel:

| Setting | Value |
|---------|-------|
| Number of training cycles | 30 |
| Learning rate | 0.0005 |
| Validation set size | 20% |
| Auto-balance dataset | Enabled |

In the neural network architecture editor (switch to "Expert mode" if using the visual
editor is insufficient):

```python
import tensorflow as tf
from tensorflow.keras.models import Sequential
from tensorflow.keras.layers import Dense, Dropout

# Model architecture (Edge Impulse Expert Mode)
model = Sequential()
model.add(Dense(20, activation='relu',
                input_shape=(input_length,),
                activity_regularizer=tf.keras.regularizers.l1(0.00001)))
model.add(Dropout(0.25))
model.add(Dense(20, activation='relu',
                activity_regularizer=tf.keras.regularizers.l1(0.00001)))
model.add(Dropout(0.25))
model.add(Dense(classes, activation='softmax', name='y_pred'))

# Compile
model.compile(optimizer=tf.keras.optimizers.Adam(learning_rate=0.0005),
              loss='categorical_crossentropy',
              metrics=['accuracy'])
```

### Why This Architecture?

- **Two hidden layers** provide enough capacity for 4-class gesture classification
  without overfitting.
- **20 neurons each** keep the model small (under 3 KB of weights).
- **Dropout** prevents overfitting on small datasets.
- **L1 regularization** encourages weight sparsity, further reducing effective model size.
- **Softmax output** produces probability scores that sum to 1.0.

---

## Training the Model

1. Click **Start training**.
2. Training runs for 30 epochs (iterations through the full dataset).
3. Watch the training progress:

```
  Epoch  1/30 - loss: 1.385 - accuracy: 0.28 - val_loss: 1.372 - val_accuracy: 0.31
  Epoch  5/30 - loss: 0.891 - accuracy: 0.62 - val_loss: 0.824 - val_accuracy: 0.68
  Epoch 10/30 - loss: 0.412 - accuracy: 0.85 - val_loss: 0.398 - val_accuracy: 0.87
  Epoch 15/30 - loss: 0.198 - accuracy: 0.93 - val_loss: 0.221 - val_accuracy: 0.92
  Epoch 20/30 - loss: 0.121 - accuracy: 0.96 - val_loss: 0.173 - val_accuracy: 0.94
  Epoch 25/30 - loss: 0.082 - accuracy: 0.97 - val_loss: 0.158 - val_accuracy: 0.95
  Epoch 30/30 - loss: 0.065 - accuracy: 0.98 - val_loss: 0.151 - val_accuracy: 0.95
```

### Interpreting Training Metrics

| Metric | Meaning | Target |
|--------|---------|--------|
| loss | Cross-entropy loss on training data | < 0.1 |
| accuracy | Fraction correct on training data | > 0.95 |
| val_loss | Loss on validation set (held-out 20%) | < 0.2 |
| val_accuracy | Accuracy on validation set | > 0.90 |

### Signs of Problems

| Observation | Problem | Fix |
|-------------|---------|-----|
| Training accuracy high, validation accuracy low | Overfitting | Increase dropout, reduce neurons, add more data |
| Both accuracies plateau below 80% | Underfitting | Increase neurons, add layers, check data quality |
| Loss oscillates wildly | Learning rate too high | Reduce to 0.0002 or 0.0001 |
| Training accuracy stuck at 25% | Random chance (4 classes) | Check data labels, verify features are generated |

---

## Evaluate: Confusion Matrix Walkthrough

After training, Edge Impulse displays a **confusion matrix** on the validation set.

### Reading the Matrix

```
                    Predicted
                wave  circle  punch  idle
  Actual wave  [ 46      1      0      1  ]   95.8%
       circle  [  0     45      2      1  ]   93.8%
        punch  [  1      0     47      0  ]   97.9%
         idle  [  0      0      0     48  ]  100.0%

  Overall Accuracy: 96.9%
```

### How to Read Each Cell

- **Diagonal (top-left to bottom-right):** Correct predictions. Higher is better.
- **Off-diagonal:** Misclassifications.
  - Row = actual class, Column = predicted class.
  - Example: 2 actual "circle" samples were predicted as "punch."

### What the Confusion Matrix Tells You

| Pattern | Interpretation | Action |
|---------|---------------|--------|
| High diagonal, low off-diagonal | Model is working well | Proceed to deployment |
| Circle confused with wave | Gestures are too similar | Make gestures more distinct, or add more data |
| Punch confused with idle | Punch is too gentle | Record more emphatic punches |
| Idle confused with everything | Idle class too variable | Record idle in a more controlled way |

### Accuracy Metrics

| Metric | Definition | Our target |
|--------|-----------|-----------|
| Accuracy | (Correct / Total) | > 90% |
| Precision (per class) | TP / (TP + FP) | > 85% |
| Recall (per class) | TP / (TP + FN) | > 85% |
| F1 score | Harmonic mean of precision and recall | > 85% |

---

## Model Testing with Test Dataset

The confusion matrix above is computed on the **validation set** (20% of training data).
For a truly unbiased evaluation, test on the held-out **test dataset**.

### Running the Test

1. Click **Model testing** in the left sidebar.
2. Click **Classify all**.
3. Edge Impulse runs inference on every test sample and reports results.

### Expected Results

```
  Test Results:
  +------------------+
  | Accuracy: 94.2%  |
  |                  |
  | wave:    93.3%   |
  | circle:  91.7%   |
  | punch:   95.8%   |
  | idle:    95.8%   |
  +------------------+
```

Test accuracy is typically 1-3% lower than validation accuracy. If the gap is much
larger (>5%), the model may be overfitting to the training data.

### Inspecting Misclassifications

Click on any misclassified sample to see:
- The raw waveform.
- The spectral features.
- The model's confidence scores for each class.

This helps you understand **why** the model failed and what data improvements to make.

---

## Model Size vs Accuracy Tradeoff

On microcontrollers, you must balance model accuracy against resource constraints.

### Resource Budget on SenseCore (ESP32-S3 N16R8)

| Resource | Available | Model budget |
|----------|-----------|-------------|
| Flash | 16 MB | ~4 MB for model (generous) |
| PSRAM | 8 MB | ~2 MB for model RAM |
| SRAM | 512 KB | ~50 KB for inference arena |
| Inference time | -- | < 100 ms target |

### How Architecture Choices Affect Size

| Architecture | Params | Flash | RAM | Accuracy |
|-------------|--------|-------|-----|----------|
| 2x Dense(10) | ~500 | 2 KB | 1 KB | ~88% |
| 2x Dense(20) | ~1,200 | 5 KB | 2 KB | ~95% |
| 2x Dense(40) | ~3,500 | 14 KB | 5 KB | ~96% |
| 3x Dense(64) | ~12,000 | 48 KB | 12 KB | ~97% |

For SenseCore's generous resources, the 2x Dense(20) architecture is an excellent
balance: 95%+ accuracy at under 5 KB.

### EON Compiler

When deploying (covered in Part 4), Edge Impulse's **EON Compiler** optimizes the model
specifically for your target hardware:

- Removes unused operations.
- Fuses layers where possible.
- Quantizes weights from float32 to int8 (optional, ~4x size reduction).
- Generates bare C++ code (no TensorFlow Lite runtime overhead).

---

## On-Device Performance

After deployment to SenseCore, you can expect the following performance characteristics:

### Inference Benchmarks (2x Dense(20), Spectral Analysis)

| Metric | Value |
|--------|-------|
| Feature extraction time | ~8 ms |
| Neural network inference | ~1 ms |
| Total inference time | ~9 ms |
| Inference per second | ~5 (with 200ms window shift) |
| Peak RAM during inference | ~4 KB |
| Model Flash usage | ~5 KB |

### What These Numbers Mean

- **9 ms total inference** is far below the 200 ms window shift. The ESP32-S3 spends most
  of its time idle or collecting data, leaving ample CPU for other tasks (BLE, WiFi, LED
  animation).
- **4 KB peak RAM** is a small fraction of the ESP32-S3's 512 KB SRAM.
- **5 KB Flash** is negligible relative to 16 MB total Flash.

SenseCore can comfortably run a much larger model if needed for more complex
classification tasks.

---

## Summary

| Step | What you did |
|------|-------------|
| Create Impulse | Configured 200 Hz, 1s window, 200ms shift |
| Spectral Analysis | Extracted frequency-domain features from 6 IMU axes |
| Neural Network | 2x Dense(20) with dropout, trained for 30 epochs |
| Evaluation | Verified >90% accuracy on confusion matrix |
| Testing | Confirmed accuracy on held-out test set |
| Size analysis | Model fits comfortably on ESP32-S3 |

**Next:** [Part 4 -- Deploying Your Model](Part4_Deploying_Your_Model.md)

---

*SenseCore Documentation -- TinyML Pipeline, Part 3*
