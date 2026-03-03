/**
 * @file ei_inference.h
 * @brief Edge Impulse inference wrapper for SenseCore gesture recognition
 *
 * Provides a buffer management layer and inference entry point for the
 * Edge Impulse gesture classification model. When no trained model is
 * present, returns a stub result (idle gesture) with a note to integrate
 * the actual model library.
 *
 * The inference pipeline:
 *   1. IMU samples are pushed into a sliding window buffer
 *   2. When the buffer is full, run_inference() classifies the window
 *   3. Returns the gesture class index and confidence score
 */

#ifndef EI_INFERENCE_H
#define EI_INFERENCE_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "drivers/icm42688.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * Configuration
 * --------------------------------------------------------------------------- */

/** Number of IMU axes used for inference (ax, ay, az, gx, gy, gz) */
#define EI_NUM_AXES             6

/** Number of samples in the inference window (matches EI model) */
#define EI_WINDOW_SIZE          50

/** Sample interval for inference input (5ms = 200Hz) */
#define EI_SAMPLE_INTERVAL_MS   5

/** Total number of features: axes * window_size */
#define EI_FEATURE_COUNT        (EI_NUM_AXES * EI_WINDOW_SIZE)

/* ---------------------------------------------------------------------------
 * Gesture class definitions
 * --------------------------------------------------------------------------- */
typedef enum {
    GESTURE_IDLE    = 0,
    GESTURE_WAVE    = 1,
    GESTURE_CIRCLE  = 2,
    GESTURE_PUNCH   = 3,
    GESTURE_COUNT   = 4,
} gesture_class_t;

/** Human-readable gesture names */
extern const char *gesture_names[GESTURE_COUNT];

/* ---------------------------------------------------------------------------
 * Inference result
 * --------------------------------------------------------------------------- */
typedef struct {
    gesture_class_t gesture;        /** Predicted gesture class */
    float confidence;               /** Confidence score (0.0 - 1.0) */
    float scores[GESTURE_COUNT];    /** Per-class confidence scores */
    bool is_anomaly;                /** True if anomaly detected */
    float anomaly_score;            /** Anomaly score (lower = more normal) */
    int64_t timestamp_ms;           /** Timestamp of inference */
} ei_inference_result_t;

/* ---------------------------------------------------------------------------
 * Function declarations
 * --------------------------------------------------------------------------- */

/**
 * @brief Initialize the inference engine
 *
 * Allocates the sliding window buffer and initializes the Edge Impulse
 * model (or stub if no model is available).
 *
 * @return ESP_OK on success
 */
esp_err_t ei_inference_init(void);

/**
 * @brief Push a new IMU sample into the sliding window
 *
 * Adds one 6-axis sample to the ring buffer. Old samples are discarded
 * when the buffer is full (FIFO behavior).
 *
 * @param data Pointer to scaled IMU data
 * @return ESP_OK on success
 */
esp_err_t ei_inference_push_sample(const icm42688_data_t *data);

/**
 * @brief Run inference on the current buffer contents
 *
 * Classifies the current sliding window of IMU data and returns
 * the predicted gesture and confidence scores.
 *
 * @param result Pointer to result struct to fill
 * @return ESP_OK on success
 */
esp_err_t ei_inference_run(ei_inference_result_t *result);

/**
 * @brief Check if the buffer has enough data for inference
 *
 * @return true if the buffer is full and ready for inference
 */
bool ei_inference_buffer_ready(void);

/**
 * @brief Reset the inference buffer
 *
 * Clears all samples from the sliding window.
 */
void ei_inference_reset_buffer(void);

/**
 * @brief Get the number of samples currently in the buffer
 *
 * @return Number of samples
 */
uint32_t ei_inference_get_sample_count(void);

/**
 * @brief Deinitialize and free resources
 */
void ei_inference_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* EI_INFERENCE_H */
