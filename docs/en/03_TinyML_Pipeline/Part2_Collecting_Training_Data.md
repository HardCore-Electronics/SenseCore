# Part 2: Collecting Training Data

A machine learning model is only as good as its training data. This guide walks you
through collecting high-quality gesture data from SenseCore using Edge Impulse.

---

## Table of Contents

1. [What Is Training Data and Why Quality Matters](#what-is-training-data-and-why-quality-matters)
2. [Data Collection Mode on SenseCore](#data-collection-mode-on-sensecore)
3. [Install Edge Impulse CLI](#install-edge-impulse-cli)
4. [Connect with Data Forwarder](#connect-with-data-forwarder)
5. [Edge Impulse Studio Setup](#edge-impulse-studio-setup)
6. [Recording Gesture Samples](#recording-gesture-samples)
7. [Record Four Classes](#record-four-classes)
8. [Data Review and Cleanup](#data-review-and-cleanup)
9. [Train/Test Split](#traintest-split)

---

## What Is Training Data and Why Quality Matters

Training data is a collection of labeled examples that teach a machine learning model
what each class "looks like." For gesture recognition, each example is a short recording
of IMU data (accelerometer + gyroscope) paired with a label (e.g., "wave," "punch").

### Why Quality Matters More Than Quantity

| Poor data | Good data |
|-----------|-----------|
| Inconsistent gesture speed | Consistent, natural pace |
| Board held differently each time | Consistent grip and orientation |
| Background noise (walking while recording) | Stationary body, only hand moves |
| Mislabeled samples | Carefully verified labels |
| One recording environment | Multiple sessions, slight variations |

**Rule of thumb:** 50 clean samples per class will outperform 500 sloppy samples.

### How Much Data Do You Need?

For a 4-class gesture classifier on SenseCore:

| Metric | Minimum | Recommended |
|--------|---------|-------------|
| Samples per class | 30 | 50-80 |
| Total recording time per class | 1 minute | 2-3 minutes |
| Number of sessions | 1 | 2-3 (different times/days) |
| Persons | 1 | 3+ (for user-independent model) |

---

## Data Collection Mode on SenseCore

SenseCore firmware includes a dedicated data collection mode that streams IMU data in
a format compatible with the Edge Impulse Data Forwarder.

### Activating Data Collection Mode

1. Connect SenseCore via USB-C.
2. **Hold the USER button (GPIO0) for 3 seconds.**
3. The LED will flash **yellow** three times to confirm mode entry.
4. SenseCore now streams raw IMU data at 200 Hz in CSV format.

### Serial Output in Data Collection Mode

```
aX,aY,aZ,gX,gY,gZ
0.012,-0.031,1.003,0.5,-0.3,0.1
0.015,-0.028,0.998,0.4,-0.2,0.2
0.010,-0.033,1.005,0.6,-0.1,0.0
...
```

The first line is the header (used by Edge Impulse to identify sensor axes). Each
subsequent line contains six comma-separated floating-point values at 200 Hz.

### Returning to Normal Mode

Press the **RESET** button, or hold the USER button for 3 seconds again. The LED returns
to the blue breathing pattern.

---

## Install Edge Impulse CLI

The Edge Impulse CLI tools enable direct communication between SenseCore and Edge Impulse
Studio.

### Prerequisites

- **Node.js** v18 or later: [https://nodejs.org/](https://nodejs.org/)
- A free **Edge Impulse** account: [https://studio.edgeimpulse.com/](https://studio.edgeimpulse.com/)

### Install the CLI

```bash
npm install -g edge-impulse-cli
```

Verify installation:

```bash
edge-impulse-data-forwarder --version
```

Expected output:

```
1.x.x     (version number)
```

### Troubleshooting Installation

| Issue | Fix |
|-------|-----|
| `npm ERR! permission denied` | Use `sudo npm install -g edge-impulse-cli` (Linux/macOS) or run terminal as Admin (Windows) |
| `node: command not found` | Install Node.js from [nodejs.org](https://nodejs.org/) |
| Proxy issues | Set `npm config set proxy http://your-proxy:port` |

---

## Connect with Data Forwarder

The **Edge Impulse Data Forwarder** reads the serial data stream from SenseCore and
forwards it to Edge Impulse Studio in the cloud.

### Step-by-Step

1. Put SenseCore in data collection mode (hold USER button 3 seconds).
2. Run the data forwarder:

```bash
edge-impulse-data-forwarder
```

3. When prompted, log in with your Edge Impulse credentials.
4. Select your SenseCore serial port when asked.
5. The forwarder will auto-detect the data format:

```
[SER] Detecting data frequency...
[SER] Detected data frequency: 200 Hz
[SER] Detected 6 sensor axes: aX, aY, aZ, gX, gY, gZ
? What name do you want to give this device? SenseCore-01
[SER] Connected to Edge Impulse.
[SER] Device "SenseCore-01" is now connected.
```

6. Leave the terminal running while you collect data in Edge Impulse Studio.

### Custom Port Selection

If you have multiple serial devices, specify the port explicitly:

```bash
# Windows
edge-impulse-data-forwarder --serial COM5

# Linux
edge-impulse-data-forwarder --serial /dev/ttyACM0

# macOS
edge-impulse-data-forwarder --serial /dev/cu.usbmodem14101
```

### Connecting to a Specific Project

If you have multiple Edge Impulse projects:

```bash
edge-impulse-data-forwarder --clean
```

This clears saved credentials and lets you select a different project.

---

## Edge Impulse Studio Setup

### Create a New Project

1. Go to [https://studio.edgeimpulse.com/](https://studio.edgeimpulse.com/).
2. Click **Create new project**.
3. Name it: `SenseCore Gesture Recognition`.
4. Select **Accelerometer data** as the project type.

### Verify Device Connection

1. In your project, click **Devices** in the left sidebar.
2. Your SenseCore should appear as a connected device with a green dot.
3. If it does not appear, check that the data forwarder is still running in the terminal.

```
  Edge Impulse Studio
  +------------------------------------------+
  | Devices                                   |
  |                                           |
  |  SenseCore-01         [Connected]  (green)|
  |  Type: Data Forwarder                     |
  |  Sensors: aX, aY, aZ, gX, gY, gZ        |
  |  Frequency: 200 Hz                        |
  +------------------------------------------+
```

### Configure the Device

The Data Forwarder automatically configures the sensor parameters. Verify these settings
in the Devices page:

| Setting | Expected Value |
|---------|---------------|
| Sensor axes | aX, aY, aZ, gX, gY, gZ |
| Frequency | 200 Hz |
| Data type | Floating point |

---

## Recording Gesture Samples

### Navigate to Data Acquisition

1. In Edge Impulse Studio, click **Data acquisition** in the left sidebar.
2. You will see the recording interface.

### Recording Settings

| Setting | Value | Reason |
|---------|-------|--------|
| Label | (the gesture name) | Identifies the class |
| Sample length | 2000 ms | Captures a full gesture with margin |
| Sensor | Built-in accelerometer | Auto-detected from data forwarder |
| Frequency | 200 Hz | Matches SenseCore output |

### Tips for Consistent Recording

1. **Sit at a desk.** Keep your elbow on the table; only move your wrist and hand.
2. **Hold SenseCore the same way every time.** USB-C port facing left, board face up.
3. **Start from idle.** Begin each sample with the board still, perform the gesture,
   then return to still.
4. **Natural pace.** Do not exaggerate. Perform gestures as you naturally would.
5. **Vary slightly.** Small variations in speed and amplitude improve model robustness.
   Do not try to be a robot.
6. **Take breaks.** After 20 samples, rest for a minute. Fatigue changes your gestures.

### Recording Workflow

For each sample:

1. Set the correct **Label** in the drop-down.
2. Click **Start sampling**.
3. A 2-second countdown begins.
4. Perform the gesture during the recording window.
5. The sample appears in the data list below.
6. Repeat.

```
  Recording Timeline (2000 ms window):
  |---idle---|---gesture---|---idle---|
  0ms      400ms        1400ms     2000ms
             ^                ^
         Start gesture    End gesture
```

---

## Record Four Classes

Record data for the following four classes. Aim for approximately 2 minutes of data per
class (about 60 two-second samples).

### Class 1: Wave

| Property | Value |
|----------|-------|
| Label | `wave` |
| Motion | Side-to-side wave (like waving goodbye) |
| Duration | 2-3 oscillations per sample |
| Key axes | Accel X (lateral), Gyro Z (yaw rotation) |

**Technique:** Hold SenseCore upright, wave your hand left and right 2-3 times within the
2-second window.

### Class 2: Circle

| Property | Value |
|----------|-------|
| Label | `circle` |
| Motion | Draw a small circle in the air |
| Duration | 1-2 full circles per sample |
| Key axes | Accel X and Y (circular pattern), Gyro Z |

**Technique:** Hold SenseCore in front of you and trace a circle roughly 15 cm in
diameter. Clockwise or counterclockwise, but be consistent within your dataset.

### Class 3: Punch

| Property | Value |
|----------|-------|
| Label | `punch` |
| Motion | Quick forward thrust |
| Duration | Single punch per sample |
| Key axes | Accel Y (forward spike), Accel Z (recoil) |

**Technique:** Start with your hand near your chest, thrust forward quickly, then
return. The motion should take less than 0.5 seconds.

### Class 4: Idle

| Property | Value |
|----------|-------|
| Label | `idle` |
| Motion | No deliberate motion |
| Duration | Full 2-second window |
| Key axes | All axes near baseline |

**Technique:** Hold SenseCore loosely in your hand while sitting normally. Small
involuntary movements are fine and actually desirable -- the model needs to learn that
small hand tremors are "not a gesture."

### Sample Count Summary

| Class | Target Samples | Target Duration |
|-------|---------------|----------------|
| wave | 60 | ~2 min |
| circle | 60 | ~2 min |
| punch | 60 | ~2 min |
| idle | 60 | ~2 min |
| **Total** | **240** | **~8 min** |

---

## Data Review and Cleanup

After recording, review your data for quality.

### Visual Inspection

1. In **Data acquisition**, click on any sample to see its waveform.
2. Look for:
   - **Clean signal:** The gesture is clearly visible against the baseline.
   - **Correct timing:** The gesture occurs within the recording window, not cut off.
   - **No artifacts:** No sudden spikes from bumping the table or USB cable.

### Common Issues and Fixes

| Issue | Symptom | Fix |
|-------|---------|-----|
| Mislabeled sample | "wave" waveform in "punch" class | Click sample > Edit label |
| Truncated gesture | Gesture starts too late | Re-record; start gesture sooner |
| Double gesture | Two gestures in one sample | Delete and re-record |
| Cable artifact | Large spike at start/end | Re-record without touching cable |
| Empty sample | Flat line, forgot to gesture | Delete sample |

### Deleting Bad Samples

1. Click the checkbox next to the sample.
2. Click **Delete selected** at the top of the data list.

### Bulk Operations

For large datasets, use the Edge Impulse CLI:

```bash
# List all samples in a project
edge-impulse-cli api-list-samples

# Delete a specific sample by ID
edge-impulse-cli api-delete-sample --sample-id 12345
```

---

## Train/Test Split

Edge Impulse automatically creates a train/test split from your data.

### What Is a Train/Test Split?

- **Training set (80%):** Used to train the model. The model sees these samples during
  learning.
- **Test set (20%):** Held back for evaluation. The model never sees these during
  training. Performance on the test set estimates real-world accuracy.

### Default Split in Edge Impulse

Edge Impulse automatically allocates approximately 80% of samples to training and 20% to
testing. You can adjust this by manually moving samples between the two sets.

### Best Practices

| Practice | Why |
|----------|-----|
| Do not touch the test set | Prevents overfitting to test data |
| Record test samples in a separate session | Ensures the test set truly represents "unseen" data |
| Balance classes | Each class should have roughly the same number of test samples |
| Review the split | Check in **Data acquisition** that both Train and Test tabs have data for all classes |

### Checking Your Split

In Edge Impulse Studio:

1. Click **Data acquisition**.
2. Toggle between **Training data** and **Test data** tabs.
3. Verify each class has samples in both tabs.

```
  Training Data           Test Data
  +-------------------+   +-------------------+
  | wave:    48 samples|   | wave:    12 samples|
  | circle:  48 samples|   | circle:  12 samples|
  | punch:   48 samples|   | punch:   12 samples|
  | idle:    48 samples|   | idle:    12 samples|
  +-------------------+   +-------------------+
  Total: 192              Total: 48
```

If a class is missing from the test set, manually move a few samples by selecting them
and clicking **Move to test set**.

---

## Summary

| Step | Action |
|------|--------|
| 1 | Activate data collection mode (hold USER 3s) |
| 2 | Install Edge Impulse CLI (`npm install -g edge-impulse-cli`) |
| 3 | Run data forwarder (`edge-impulse-data-forwarder`) |
| 4 | Create project in Edge Impulse Studio |
| 5 | Record ~60 samples per class (wave, circle, punch, idle) |
| 6 | Review and clean data |
| 7 | Verify 80/20 train/test split |

**Next:** [Part 3 -- Training on Edge Impulse](Part3_Training_on_Edge_Impulse.md)

---

*SenseCore Documentation -- TinyML Pipeline, Part 2*
