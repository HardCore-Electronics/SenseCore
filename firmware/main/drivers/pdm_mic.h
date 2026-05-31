/**
 * @file pdm_mic.h
 * @brief PDM microphone driver (I2S) for SenseCore
 *
 * Captures audio from the on-board MSM261DGT003 PDM microphone using
 * the ESP32-S3 I2S peripheral in PDM RX mode.
 * CLK = GPIO38, DATA = GPIO39, L/R tied to GND (left channel).
 */

#ifndef PDM_MIC_H
#define PDM_MIC_H

#include "esp_err.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief PDM microphone configuration
 */
typedef struct {
    int clk_gpio;           /**< PDM clock GPIO (default: 38) */
    int data_gpio;          /**< PDM data GPIO (default: 39) */
    uint32_t sample_rate;   /**< Sample rate in Hz (default: 16000) */
} pdm_mic_config_t;

/**
 * @brief Initialize PDM microphone
 * @param config Pointer to configuration
 * @return ESP_OK on success
 */
esp_err_t pdm_mic_init(const pdm_mic_config_t *config);

/**
 * @brief Read audio samples from microphone
 * @param[out] buffer Buffer to fill with 16-bit signed PCM samples
 * @param samples Number of samples to read
 * @param timeout_ms Timeout in milliseconds
 * @return Number of samples actually read, or -1 on error
 */
int pdm_mic_read(int16_t *buffer, size_t samples, uint32_t timeout_ms);

/**
 * @brief Stop and deinitialize microphone
 * @return ESP_OK on success
 */
esp_err_t pdm_mic_deinit(void);

/**
 * @brief Check if microphone is initialized and ready
 * @return true if ready
 */
bool pdm_mic_is_ready(void);

#ifdef __cplusplus
}
#endif

#endif /* PDM_MIC_H */
