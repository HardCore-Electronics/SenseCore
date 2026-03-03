# Firmware API Reference

This document provides a complete reference for the SenseCore firmware APIs, including
the ICM-42688-P driver, WS2812B LED driver, Edge Impulse integration, application mode
management, and build configuration options.

---

## Table of Contents

1. [ICM-42688-P Driver API](#icm-42688-p-driver-api)
2. [WS2812B Driver API](#ws2812b-driver-api)
3. [Edge Impulse Integration API](#edge-impulse-integration-api)
4. [Application Mode APIs](#application-mode-apis)
5. [Configuration Defines and Build Options](#configuration-defines-and-build-options)

---

## ICM-42688-P Driver API

Header: `drivers/icm42688.h`

### Data Structures

```c
/**
 * Raw IMU data (16-bit signed integers, straight from the sensor).
 */
typedef struct {
    int16_t accel_x;    /**< Accelerometer X axis, raw */
    int16_t accel_y;    /**< Accelerometer Y axis, raw */
    int16_t accel_z;    /**< Accelerometer Z axis, raw */
    int16_t gyro_x;     /**< Gyroscope X axis, raw */
    int16_t gyro_y;     /**< Gyroscope Y axis, raw */
    int16_t gyro_z;     /**< Gyroscope Z axis, raw */
    int16_t temp;       /**< Temperature, raw */
} icm42688_raw_data_t;

/**
 * Scaled IMU data (physical units: g for accel, dps for gyro, C for temp).
 */
typedef struct {
    float accel_x;      /**< Accelerometer X in g */
    float accel_y;      /**< Accelerometer Y in g */
    float accel_z;      /**< Accelerometer Z in g */
    float gyro_x;       /**< Gyroscope X in degrees/sec */
    float gyro_y;       /**< Gyroscope Y in degrees/sec */
    float gyro_z;       /**< Gyroscope Z in degrees/sec */
    float temp_c;       /**< Temperature in degrees Celsius */
} icm42688_scaled_data_t;

/**
 * Accelerometer full-scale range options.
 */
typedef enum {
    ICM42688_ACCEL_RANGE_2G  = 0x03,   /**< +/- 2g */
    ICM42688_ACCEL_RANGE_4G  = 0x02,   /**< +/- 4g (default) */
    ICM42688_ACCEL_RANGE_8G  = 0x01,   /**< +/- 8g */
    ICM42688_ACCEL_RANGE_16G = 0x00,   /**< +/- 16g */
} icm42688_accel_range_t;

/**
 * Gyroscope full-scale range options.
 */
typedef enum {
    ICM42688_GYRO_RANGE_250DPS  = 0x03,  /**< +/- 250 dps */
    ICM42688_GYRO_RANGE_500DPS  = 0x02,  /**< +/- 500 dps (default) */
    ICM42688_GYRO_RANGE_1000DPS = 0x01,  /**< +/- 1000 dps */
    ICM42688_GYRO_RANGE_2000DPS = 0x00,  /**< +/- 2000 dps */
} icm42688_gyro_range_t;

/**
 * Output Data Rate options.
 */
typedef enum {
    ICM42688_ODR_32KHZ    = 0x01,  /**< 32 kHz */
    ICM42688_ODR_16KHZ    = 0x02,  /**< 16 kHz */
    ICM42688_ODR_8KHZ     = 0x03,  /**< 8 kHz */
    ICM42688_ODR_4KHZ     = 0x04,  /**< 4 kHz */
    ICM42688_ODR_2KHZ     = 0x05,  /**< 2 kHz */
    ICM42688_ODR_1KHZ     = 0x06,  /**< 1 kHz */
    ICM42688_ODR_200HZ    = 0x07,  /**< 200 Hz (default) */
    ICM42688_ODR_100HZ    = 0x08,  /**< 100 Hz */
    ICM42688_ODR_50HZ     = 0x09,  /**< 50 Hz */
    ICM42688_ODR_25HZ     = 0x0A,  /**< 25 Hz */
    ICM42688_ODR_12_5HZ   = 0x0B,  /**< 12.5 Hz */
} icm42688_odr_t;

/**
 * Full sensor configuration structure.
 */
typedef struct {
    icm42688_accel_range_t accel_range;  /**< Accelerometer range */
    icm42688_gyro_range_t  gyro_range;   /**< Gyroscope range */
    icm42688_odr_t         accel_odr;    /**< Accelerometer output data rate */
    icm42688_odr_t         gyro_odr;     /**< Gyroscope output data rate */
    bool                   use_fifo;     /**< Enable FIFO buffering */
    uint16_t               fifo_watermark; /**< FIFO watermark in bytes (max 2048) */
    uint8_t                spi_speed_mhz;  /**< SPI clock in MHz (default 8) */
} icm42688_config_t;
```

### Initialization and Configuration

#### `icm42688_init`

```c
/**
 * Initialize the ICM-42688-P with default configuration.
 *
 * Default settings:
 *   - Accel: +/-4g, 200 Hz
 *   - Gyro: +/-500 dps, 200 Hz
 *   - FIFO: disabled
 *   - SPI: 8 MHz
 *
 * @return ESP_OK on success, ESP_ERR_NOT_FOUND if WHO_AM_I check fails,
 *         ESP_ERR_INVALID_STATE if SPI initialization fails.
 */
esp_err_t icm42688_init(void);
```

#### `icm42688_configure`

```c
/**
 * Apply a full configuration to the ICM-42688-P.
 *
 * Can be called after icm42688_init() to change settings at runtime.
 * The sensor is briefly placed in standby mode during reconfiguration.
 *
 * @param config  Pointer to configuration structure.
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG if config is NULL.
 */
esp_err_t icm42688_configure(const icm42688_config_t *config);
```

### Data Reading

#### `icm42688_read_raw`

```c
/**
 * Read raw (unscaled) sensor data from all six axes plus temperature.
 *
 * Returns the most recent sample from the sensor data registers.
 * Values are 16-bit signed integers in the sensor's native format.
 *
 * @param data  Pointer to raw data structure to fill.
 * @return ESP_OK on success, ESP_ERR_TIMEOUT if SPI transfer fails.
 */
esp_err_t icm42688_read_raw(icm42688_raw_data_t *data);
```

#### `icm42688_read_scaled`

```c
/**
 * Read scaled sensor data in physical units.
 *
 * Convenience function that reads raw data and converts to:
 *   - Accelerometer: g (gravitational acceleration)
 *   - Gyroscope: dps (degrees per second)
 *   - Temperature: degrees Celsius
 *
 * @param ax  Pointer to receive accel X in g (can be NULL).
 * @param ay  Pointer to receive accel Y in g (can be NULL).
 * @param az  Pointer to receive accel Z in g (can be NULL).
 * @param gx  Pointer to receive gyro X in dps (can be NULL).
 * @param gy  Pointer to receive gyro Y in dps (can be NULL).
 * @param gz  Pointer to receive gyro Z in dps (can be NULL).
 * @return ESP_OK on success.
 */
esp_err_t icm42688_read_scaled(float *ax, float *ay, float *az,
                                float *gx, float *gy, float *gz);
```

### Self-Test

#### `icm42688_self_test`

```c
/**
 * Run the built-in self-test of the ICM-42688-P.
 *
 * The self-test applies an electrostatic force to the MEMS elements and
 * verifies the response is within expected limits. This confirms the
 * sensor is functioning correctly.
 *
 * The sensor is temporarily placed in self-test mode and restored to
 * its previous configuration afterward.
 *
 * @param accel_pass  Pointer to receive accelerometer test result (true=pass).
 * @param gyro_pass   Pointer to receive gyroscope test result (true=pass).
 * @return ESP_OK on success (regardless of pass/fail),
 *         ESP_ERR_TIMEOUT if communication fails.
 */
esp_err_t icm42688_self_test(bool *accel_pass, bool *gyro_pass);
```

### FIFO Operations

#### `icm42688_configure_fifo`

```c
/**
 * Configure and enable the FIFO buffer.
 *
 * The FIFO stores sensor samples in a hardware buffer, reducing the
 * frequency of SPI reads and preventing data loss during CPU-intensive
 * operations (like ML inference).
 *
 * @param enable     Enable or disable FIFO.
 * @param watermark  Number of bytes before INT1 fires (max 2048).
 *                   Each 6-axis sample is 12 bytes.
 * @return ESP_OK on success.
 */
esp_err_t icm42688_configure_fifo(bool enable, uint16_t watermark);
```

#### `icm42688_read_fifo`

```c
/**
 * Read all available samples from the FIFO buffer.
 *
 * Reads up to max_samples from the FIFO. The actual number of samples
 * read is returned in num_read. The FIFO is automatically advanced.
 *
 * @param buffer       Array of raw data structures to fill.
 * @param max_samples  Maximum number of samples to read.
 * @param num_read     Pointer to receive actual number of samples read.
 * @return ESP_OK on success, ESP_ERR_INVALID_SIZE if FIFO is empty.
 */
esp_err_t icm42688_read_fifo(icm42688_raw_data_t *buffer,
                              uint16_t max_samples,
                              uint16_t *num_read);
```

### ODR and Range Configuration

#### `icm42688_set_odr`

```c
/**
 * Set the Output Data Rate for both accelerometer and gyroscope.
 *
 * @param accel_odr  Accelerometer ODR.
 * @param gyro_odr   Gyroscope ODR (can differ from accel_odr).
 * @return ESP_OK on success.
 */
esp_err_t icm42688_set_odr(icm42688_odr_t accel_odr,
                            icm42688_odr_t gyro_odr);
```

#### `icm42688_set_accel_range`

```c
/**
 * Set the accelerometer full-scale range.
 *
 * Changing the range also updates the internal scaling factor used by
 * icm42688_read_scaled().
 *
 * @param range  Accelerometer range (+/-2g, +/-4g, +/-8g, or +/-16g).
 * @return ESP_OK on success.
 */
esp_err_t icm42688_set_accel_range(icm42688_accel_range_t range);
```

#### `icm42688_set_gyro_range`

```c
/**
 * Set the gyroscope full-scale range.
 *
 * @param range  Gyroscope range (+/-250, +/-500, +/-1000, or +/-2000 dps).
 * @return ESP_OK on success.
 */
esp_err_t icm42688_set_gyro_range(icm42688_gyro_range_t range);
```

---

## WS2812B Driver API

Header: `drivers/ws2812.h`

The WS2812B driver uses the ESP32-S3 RMT (Remote Control Transceiver) peripheral for
precise timing of the one-wire protocol.

### Initialization

#### `ws2812_init`

```c
/**
 * Initialize the WS2812B LED driver.
 *
 * Configures the RMT peripheral on the LED_PIN (GPIO48) for WS2812B
 * timing. The LED is set to off (0, 0, 0) after initialization.
 *
 * @return ESP_OK on success.
 */
esp_err_t ws2812_init(void);
```

### Color Control

#### `ws2812_set_color`

```c
/**
 * Set the LED to a static color.
 *
 * Cancels any active animation (breathing, flashing) and sets a solid color.
 *
 * @param r  Red component (0-255).
 * @param g  Green component (0-255).
 * @param b  Blue component (0-255).
 * @return ESP_OK on success.
 */
esp_err_t ws2812_set_color(uint8_t r, uint8_t g, uint8_t b);
```

### Animations

#### `ws2812_breathe`

```c
/**
 * Start a breathing (pulsing) animation.
 *
 * The LED smoothly fades between off and the specified color in a
 * sinusoidal pattern. The animation runs in a background task and
 * continues until interrupted by ws2812_set_color() or ws2812_flash().
 *
 * @param r          Red component at peak brightness (0-255).
 * @param g          Green component at peak brightness (0-255).
 * @param b          Blue component at peak brightness (0-255).
 * @param period_ms  Full cycle period in milliseconds (default: 2000).
 * @return ESP_OK on success.
 */
esp_err_t ws2812_breathe(uint8_t r, uint8_t g, uint8_t b,
                          uint32_t period_ms);
```

#### `ws2812_flash`

```c
/**
 * Flash the LED a specific color for a given duration.
 *
 * The LED is set to the specified color, held for duration_ms, then
 * returns to its previous state (solid color or animation).
 *
 * This function is non-blocking; the flash runs in a background task.
 *
 * @param r            Red component (0-255).
 * @param g            Green component (0-255).
 * @param b            Blue component (0-255).
 * @param duration_ms  Flash duration in milliseconds.
 * @return ESP_OK on success.
 */
esp_err_t ws2812_flash(uint8_t r, uint8_t g, uint8_t b,
                        uint32_t duration_ms);
```

### Utility

#### `ws2812_off`

```c
/**
 * Turn the LED off and cancel any active animation.
 *
 * Equivalent to ws2812_set_color(0, 0, 0).
 *
 * @return ESP_OK on success.
 */
esp_err_t ws2812_off(void);
```

#### `ws2812_set_brightness`

```c
/**
 * Set the global brightness multiplier.
 *
 * All subsequent color values are scaled by (brightness / 255).
 * This affects ws2812_set_color(), ws2812_breathe(), and ws2812_flash().
 *
 * @param brightness  Global brightness (0-255). Default: 128.
 * @return ESP_OK on success.
 */
esp_err_t ws2812_set_brightness(uint8_t brightness);
```

---

## Edge Impulse Integration API

Header: `edge_impulse/ei_inference.h`

This API wraps the Edge Impulse SDK to provide a simplified interface for SenseCore
applications.

### Data Structures

```c
/**
 * Inference result structure.
 */
typedef struct {
    const char *label;     /**< Name of the predicted class */
    float confidence;      /**< Confidence score (0.0 to 1.0) */
    int class_index;       /**< Index of the predicted class */
    float scores[EI_CLASSIFIER_LABEL_COUNT]; /**< All class scores */
    float anomaly_score;   /**< Anomaly score (if anomaly detection enabled) */
    float inference_ms;    /**< Time taken for inference in milliseconds */
    float dsp_ms;          /**< Time taken for DSP (feature extraction) in ms */
} ei_result_t;
```

### Initialization

#### `ei_inference_init`

```c
/**
 * Initialize the Edge Impulse inference engine.
 *
 * Allocates memory for the inference arena, loads the model, and
 * performs a warm-up inference to populate caches.
 *
 * Must be called once before ei_run_inference().
 *
 * @return ESP_OK on success, ESP_ERR_NO_MEM if allocation fails.
 */
esp_err_t ei_inference_init(void);
```

### Running Inference

#### `ei_run_inference`

```c
/**
 * Run inference on a buffer of sensor data.
 *
 * The buffer must contain exactly EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE
 * float values, organized as interleaved axis data:
 *   [aX0, aY0, aZ0, gX0, gY0, gZ0, aX1, aY1, aZ1, gX1, gY1, gZ1, ...]
 *
 * @param buffer       Input data buffer (float array).
 * @param buffer_size  Number of elements in the buffer.
 * @param result       Pointer to result structure to fill.
 * @return ESP_OK on success, ESP_ERR_INVALID_SIZE if buffer_size is wrong,
 *         ESP_ERR_INVALID_STATE if not initialized.
 */
esp_err_t ei_run_inference(const float *buffer, size_t buffer_size,
                            ei_result_t *result);
```

### Result Access

#### `ei_get_result`

```c
/**
 * Get the most recent inference result.
 *
 * Returns the result from the last call to ei_run_inference() without
 * running a new inference. Useful for accessing results from a
 * different task.
 *
 * @param result  Pointer to result structure to fill.
 * @return ESP_OK on success, ESP_ERR_INVALID_STATE if no inference
 *         has been run yet.
 */
esp_err_t ei_get_result(ei_result_t *result);
```

### Data Forwarder

#### `ei_data_forwarder_start`

```c
/**
 * Start the Edge Impulse Data Forwarder output mode.
 *
 * Streams IMU data to the serial port in a format compatible with the
 * Edge Impulse Data Forwarder CLI tool. Inference is paused while the
 * data forwarder is active.
 *
 * @param odr          Output data rate in Hz.
 * @param include_gyro Include gyroscope data (true) or accel only (false).
 * @return ESP_OK on success.
 */
esp_err_t ei_data_forwarder_start(uint16_t odr, bool include_gyro);
```

#### `ei_data_forwarder_stop`

```c
/**
 * Stop the Edge Impulse Data Forwarder and resume normal inference.
 *
 * @return ESP_OK on success, ESP_ERR_INVALID_STATE if not running.
 */
esp_err_t ei_data_forwarder_stop(void);
```

---

## Application Mode APIs

Header: `app_modes.h`

SenseCore firmware supports multiple operating modes, selectable via the USER button
or serial commands.

### Mode Enumeration

```c
/**
 * Application operating modes.
 */
typedef enum {
    APP_MODE_INFERENCE,       /**< Continuous gesture inference (default) */
    APP_MODE_DATA_FORWARDER,  /**< Edge Impulse data collection */
    APP_MODE_RAW_STREAM,      /**< Raw IMU data streaming (CSV) */
    APP_MODE_SELF_TEST,       /**< Sensor self-test */
    APP_MODE_BLE_HID,         /**< BLE HID keyboard mode */
    APP_MODE_SLEEP,           /**< Deep sleep (wake on button press) */
} app_mode_t;
```

### Mode Control

#### `app_mode_set`

```c
/**
 * Switch to a new application mode.
 *
 * The current mode is cleanly shut down (tasks stopped, peripherals
 * reconfigured) before the new mode is started.
 *
 * @param mode  The target mode.
 * @return ESP_OK on success.
 */
esp_err_t app_mode_set(app_mode_t mode);
```

#### `app_mode_get`

```c
/**
 * Get the current application mode.
 *
 * @return The current mode.
 */
app_mode_t app_mode_get(void);
```

### Button Behavior

| Action | Result |
|--------|--------|
| Short press (<500 ms) | Application-specific (e.g., trigger single inference) |
| Long press (3 seconds) | Cycle to next mode |
| Double press | Toggle BLE HID mode |
| Hold during reset | Enter bootloader (ROM recovery) |

---

## Configuration Defines and Build Options

Header: `sensecore_config.h`

### Pin Assignments

```c
/* SPI bus - ICM-42688-P */
#define PIN_IMU_CS          16
#define PIN_IMU_INT1        15
#define PIN_SPI_SCK         17
#define PIN_SPI_MOSI        18
#define PIN_SPI_MISO        19

/* I2C bus - Qwiic / STEMMA QT */
#define PIN_I2C_SDA         20
#define PIN_I2C_SCL         21

/* WS2812B LED */
#define PIN_LED_WS2812      48

/* User button */
#define PIN_BUTTON_USER     0

/* Battery voltage sense (via divider) */
#define PIN_VBAT_SENSE      7
```

### IMU Defaults

```c
/* Default IMU configuration */
#define IMU_DEFAULT_ACCEL_RANGE     ICM42688_ACCEL_RANGE_4G
#define IMU_DEFAULT_GYRO_RANGE      ICM42688_GYRO_RANGE_500DPS
#define IMU_DEFAULT_ACCEL_ODR       ICM42688_ODR_200HZ
#define IMU_DEFAULT_GYRO_ODR        ICM42688_ODR_200HZ
#define IMU_DEFAULT_SPI_SPEED_MHZ   8
```

### Inference Configuration

```c
/* Edge Impulse inference settings */
#define EI_CONFIDENCE_THRESHOLD     0.70f   /**< Minimum confidence to act */
#define EI_WINDOW_SHIFT_MS          200     /**< Inference window shift */
#define EI_ANOMALY_THRESHOLD        0.50f   /**< Anomaly score threshold */
```

### LED Configuration

```c
/* WS2812B LED settings */
#define LED_DEFAULT_BRIGHTNESS      128     /**< Default brightness (0-255) */
#define LED_BREATHE_PERIOD_MS       2000    /**< Default breathing period */

/* LED colors for each gesture class */
#define LED_COLOR_IDLE_R        0
#define LED_COLOR_IDLE_G        0
#define LED_COLOR_IDLE_B        128

#define LED_COLOR_WAVE_R        0
#define LED_COLOR_WAVE_G        255
#define LED_COLOR_WAVE_B        0

#define LED_COLOR_CIRCLE_R      128
#define LED_COLOR_CIRCLE_G      0
#define LED_COLOR_CIRCLE_B      255

#define LED_COLOR_PUNCH_R       255
#define LED_COLOR_PUNCH_G       0
#define LED_COLOR_PUNCH_B       0
```

### WiFi and BLE Configuration

```c
/* WiFi (for data logging, OTA updates) */
#define WIFI_SSID_MAX_LEN       32
#define WIFI_PASS_MAX_LEN       64
#define WIFI_CONNECT_TIMEOUT_MS 10000

/* BLE HID settings */
#define BLE_DEVICE_NAME         "SenseCore"
#define BLE_MANUFACTURER        "SenseCore"
#define BLE_HID_REPORT_ID       1
```

### Build Options (CMake / Kconfig)

These options can be set via `idf.py menuconfig` under the **SenseCore Configuration**
menu:

| Option | Default | Description |
|--------|---------|-------------|
| `CONFIG_SENSECORE_ENABLE_BLE` | y | Enable BLE stack |
| `CONFIG_SENSECORE_ENABLE_WIFI` | y | Enable WiFi stack |
| `CONFIG_SENSECORE_ENABLE_EI` | y | Enable Edge Impulse inference |
| `CONFIG_SENSECORE_LOG_LEVEL` | INFO | Serial log verbosity (NONE/ERROR/WARN/INFO/DEBUG) |
| `CONFIG_SENSECORE_OTA_ENABLED` | n | Enable over-the-air firmware updates |
| `CONFIG_SENSECORE_BATTERY_MONITOR` | y | Enable battery voltage monitoring |
| `CONFIG_SENSECORE_USB_CDC` | y | Enable USB CDC serial output |

### Disabling Unused Features to Save Resources

To minimize firmware size and power consumption, disable features you do not need:

```bash
# Example: build with BLE and WiFi disabled (IMU + inference only)
idf.py menuconfig
# Navigate to: SenseCore Configuration
#   [x] Enable Edge Impulse inference
#   [ ] Enable BLE stack          (uncheck)
#   [ ] Enable WiFi stack         (uncheck)
#   [ ] Enable OTA updates        (uncheck)
```

This can save approximately 200 KB of Flash and reduce active power consumption by
~40 mA (WiFi radio disabled).

---

*SenseCore Documentation -- Firmware API Reference*
