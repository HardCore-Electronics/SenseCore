/**
 * @file ei_inference.c
 * @brief Edge Impulse inference wrapper implementation
 *
 * Manages a sliding window buffer of IMU samples and runs gesture
 * classification. Currently implements a stub classifier that returns
 * idle gesture. To integrate a trained model:
 *
 *   1. Train your model in Edge Impulse Studio
 *   2. Export as C++ library for ESP32
 *   3. Add the library to the project
 *   4. Replace the stub classifier in run_classifier_stub() with
 *      the actual EI run_classifier() call
 *
 * The buffer uses a ring buffer approach for efficient sliding window
 * management without memory copies on each new sample.
 */

#include <string.h>
#include <math.h>
#include "ei_inference.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "EI_INFER";

/* ---------------------------------------------------------------------------
 * Gesture name strings
 * --------------------------------------------------------------------------- */
const char *gesture_names[GESTURE_COUNT] = {
    "idle",
    "wave",
    "circle",
    "punch",
};

/* ---------------------------------------------------------------------------
 * Module state
 * --------------------------------------------------------------------------- */

/** Ring buffer for sliding window: stores raw feature values */
static float *s_feature_buffer = NULL;

/** Current write index in the ring buffer */
static uint32_t s_write_index = 0;

/** Number of valid samples in the buffer */
static uint32_t s_sample_count = 0;

/** Initialization flag */
static bool s_initialized = false;

/** Mutex for thread-safe buffer access */
static SemaphoreHandle_t s_buffer_mutex = NULL;

/* ---------------------------------------------------------------------------
 * Stub classifier
 * --------------------------------------------------------------------------- */

/**
 * @brief Stub classifier that returns idle gesture
 *
 * This function replaces the real Edge Impulse run_classifier() when
 * no trained model is available. It performs simple threshold-based
 * motion detection as a placeholder:
 *   - Computes RMS of acceleration magnitude
 *   - If motion exceeds threshold, returns wave (most common gesture)
 *   - Otherwise returns idle
 *
 * TODO: Replace this with actual EI model inference:
 *   #include "edge-impulse-sdk/classifier/ei_run_classifier.h"
 *   signal_t signal;
 *   ei_impulse_result_t result;
 *   EI_IMPULSE_ERROR err = run_classifier(&signal, &result, false);
 */
static esp_err_t run_classifier_stub(const float *features, uint32_t feature_count,
                                     ei_inference_result_t *result)
{
    /*
     * Simple motion energy computation for stub behavior.
     * Calculate the variance of the acceleration magnitude across the window.
     */
    float accel_energy = 0.0f;
    float gyro_energy = 0.0f;

    for (uint32_t i = 0; i < feature_count; i += EI_NUM_AXES) {
        float ax = features[i + 0];
        float ay = features[i + 1];
        float az = features[i + 2];
        float gx = features[i + 3];
        float gy = features[i + 4];
        float gz = features[i + 5];

        /* Acceleration magnitude deviation from 1g (gravity) */
        float accel_mag = sqrtf(ax * ax + ay * ay + az * az);
        float accel_dev = accel_mag - 1.0f;
        accel_energy += accel_dev * accel_dev;

        /* Gyro magnitude (rotation rate) */
        gyro_energy += gx * gx + gy * gy + gz * gz;
    }

    uint32_t num_samples = feature_count / EI_NUM_AXES;
    accel_energy /= (float)num_samples;
    gyro_energy  /= (float)num_samples;

    /* Classify based on energy thresholds (very rough stub) */
    result->gesture = GESTURE_IDLE;
    result->confidence = 0.0f;

    /* Initialize all scores to near-zero */
    for (int i = 0; i < GESTURE_COUNT; i++) {
        result->scores[i] = 0.01f;
    }

    if (accel_energy < 0.1f && gyro_energy < 100.0f) {
        /* Low motion = idle */
        result->gesture = GESTURE_IDLE;
        result->scores[GESTURE_IDLE] = 0.90f;
        result->scores[GESTURE_WAVE] = 0.04f;
        result->scores[GESTURE_CIRCLE] = 0.03f;
        result->scores[GESTURE_PUNCH] = 0.03f;
    } else if (gyro_energy > 5000.0f && accel_energy > 2.0f) {
        /* High rotation + high acceleration = punch */
        result->gesture = GESTURE_PUNCH;
        result->scores[GESTURE_IDLE] = 0.05f;
        result->scores[GESTURE_WAVE] = 0.10f;
        result->scores[GESTURE_CIRCLE] = 0.10f;
        result->scores[GESTURE_PUNCH] = 0.75f;
    } else if (gyro_energy > 2000.0f) {
        /* High rotation = circle */
        result->gesture = GESTURE_CIRCLE;
        result->scores[GESTURE_IDLE] = 0.05f;
        result->scores[GESTURE_WAVE] = 0.15f;
        result->scores[GESTURE_CIRCLE] = 0.70f;
        result->scores[GESTURE_PUNCH] = 0.10f;
    } else if (accel_energy > 0.3f) {
        /* Moderate motion = wave */
        result->gesture = GESTURE_WAVE;
        result->scores[GESTURE_IDLE] = 0.10f;
        result->scores[GESTURE_WAVE] = 0.70f;
        result->scores[GESTURE_CIRCLE] = 0.10f;
        result->scores[GESTURE_PUNCH] = 0.10f;
    } else {
        /* Default to idle */
        result->gesture = GESTURE_IDLE;
        result->scores[GESTURE_IDLE] = 0.80f;
        result->scores[GESTURE_WAVE] = 0.08f;
        result->scores[GESTURE_CIRCLE] = 0.06f;
        result->scores[GESTURE_PUNCH] = 0.06f;
    }

    result->confidence = result->scores[result->gesture];
    result->is_anomaly = false;
    result->anomaly_score = 0.0f;

    ESP_LOGD(TAG, "Stub classifier: %s (%.1f%%) [energy: accel=%.3f, gyro=%.1f]",
             gesture_names[result->gesture], result->confidence * 100.0f,
             accel_energy, gyro_energy);

    return ESP_OK;
}

/* ---------------------------------------------------------------------------
 * Public API
 * --------------------------------------------------------------------------- */

esp_err_t ei_inference_init(void)
{
    if (s_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    /* Allocate feature buffer */
    s_feature_buffer = (float *)calloc(EI_FEATURE_COUNT, sizeof(float));
    if (s_feature_buffer == NULL) {
        ESP_LOGE(TAG, "Failed to allocate feature buffer (%d floats)",
                 EI_FEATURE_COUNT);
        return ESP_ERR_NO_MEM;
    }

    /* Create buffer mutex */
    s_buffer_mutex = xSemaphoreCreateMutex();
    if (s_buffer_mutex == NULL) {
        free(s_feature_buffer);
        s_feature_buffer = NULL;
        ESP_LOGE(TAG, "Failed to create buffer mutex");
        return ESP_ERR_NO_MEM;
    }

    s_write_index = 0;
    s_sample_count = 0;
    s_initialized = true;

    ESP_LOGI(TAG, "Inference engine initialized (window=%d samples, %d features)",
             EI_WINDOW_SIZE, EI_FEATURE_COUNT);
    ESP_LOGW(TAG, "Using STUB classifier - integrate EI model for real inference");

    return ESP_OK;
}

esp_err_t ei_inference_push_sample(const icm42688_data_t *data)
{
    if (!s_initialized || data == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(s_buffer_mutex, pdMS_TO_TICKS(10)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    /* Write 6 axis values at the current ring buffer position */
    uint32_t offset = s_write_index * EI_NUM_AXES;
    s_feature_buffer[offset + 0] = data->ax;
    s_feature_buffer[offset + 1] = data->ay;
    s_feature_buffer[offset + 2] = data->az;
    s_feature_buffer[offset + 3] = data->gx;
    s_feature_buffer[offset + 4] = data->gy;
    s_feature_buffer[offset + 5] = data->gz;

    /* Advance write pointer (ring buffer wrap) */
    s_write_index = (s_write_index + 1) % EI_WINDOW_SIZE;

    if (s_sample_count < EI_WINDOW_SIZE) {
        s_sample_count++;
    }

    xSemaphoreGive(s_buffer_mutex);
    return ESP_OK;
}

esp_err_t ei_inference_run(ei_inference_result_t *result)
{
    if (!s_initialized || result == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!ei_inference_buffer_ready()) {
        ESP_LOGW(TAG, "Buffer not full yet (%lu/%d samples)",
                 (unsigned long)s_sample_count, EI_WINDOW_SIZE);
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(s_buffer_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    /*
     * Linearize the ring buffer into a contiguous feature array.
     * The ring buffer write index points to the oldest sample,
     * so we read from write_index to end, then from 0 to write_index.
     */
    float *linear_features = (float *)malloc(EI_FEATURE_COUNT * sizeof(float));
    if (linear_features == NULL) {
        xSemaphoreGive(s_buffer_mutex);
        return ESP_ERR_NO_MEM;
    }

    uint32_t read_idx = s_write_index;  /* Oldest sample position */
    for (uint32_t i = 0; i < EI_WINDOW_SIZE; i++) {
        uint32_t src_offset = read_idx * EI_NUM_AXES;
        uint32_t dst_offset = i * EI_NUM_AXES;
        memcpy(&linear_features[dst_offset],
               &s_feature_buffer[src_offset],
               EI_NUM_AXES * sizeof(float));
        read_idx = (read_idx + 1) % EI_WINDOW_SIZE;
    }

    xSemaphoreGive(s_buffer_mutex);

    /* Record timestamp */
    result->timestamp_ms = esp_timer_get_time() / 1000;

    /* Run classification */
    esp_err_t ret = run_classifier_stub(linear_features, EI_FEATURE_COUNT, result);

    free(linear_features);
    return ret;
}

bool ei_inference_buffer_ready(void)
{
    return s_initialized && (s_sample_count >= EI_WINDOW_SIZE);
}

void ei_inference_reset_buffer(void)
{
    if (!s_initialized) return;

    if (xSemaphoreTake(s_buffer_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        memset(s_feature_buffer, 0, EI_FEATURE_COUNT * sizeof(float));
        s_write_index = 0;
        s_sample_count = 0;
        xSemaphoreGive(s_buffer_mutex);
    }

    ESP_LOGI(TAG, "Inference buffer reset");
}

uint32_t ei_inference_get_sample_count(void)
{
    return s_sample_count;
}

void ei_inference_deinit(void)
{
    if (!s_initialized) return;

    if (s_buffer_mutex != NULL) {
        vSemaphoreDelete(s_buffer_mutex);
        s_buffer_mutex = NULL;
    }

    if (s_feature_buffer != NULL) {
        free(s_feature_buffer);
        s_feature_buffer = NULL;
    }

    s_initialized = false;
    s_write_index = 0;
    s_sample_count = 0;

    ESP_LOGI(TAG, "Inference engine deinitialized");
}
