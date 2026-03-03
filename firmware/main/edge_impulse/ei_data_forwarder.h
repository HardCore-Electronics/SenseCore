/**
 * @file ei_data_forwarder.h
 * @brief Edge Impulse Data Forwarder protocol for SenseCore
 *
 * Streams IMU data over USB serial in the format expected by the
 * Edge Impulse CLI data forwarder tool. This allows direct data
 * collection from the SenseCore board into Edge Impulse Studio
 * for model training.
 *
 * Protocol format: "ax,ay,az,gx,gy,gz\r\n"
 *   - Values are floating point (g for accel, dps for gyro)
 *   - One line per sample at the configured sample rate
 *   - Comma-separated, CRLF terminated
 *
 * Usage with EI CLI:
 *   $ edge-impulse-data-forwarder --frequency 200
 */

#ifndef EI_DATA_FORWARDER_H
#define EI_DATA_FORWARDER_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * Configuration
 * --------------------------------------------------------------------------- */

/** Default data output rate in Hz (must match IMU ODR) */
#define EI_DF_DEFAULT_FREQUENCY_HZ  200

/** Maximum line length for one data sample */
#define EI_DF_LINE_BUFFER_SIZE      128

/* ---------------------------------------------------------------------------
 * Function declarations
 * --------------------------------------------------------------------------- */

/**
 * @brief Initialize the data forwarder
 *
 * @param frequency_hz Sample output rate in Hz
 * @return ESP_OK on success
 */
esp_err_t ei_data_forwarder_init(uint32_t frequency_hz);

/**
 * @brief Start streaming data over serial
 *
 * Begins continuous output of IMU data in EI Data Forwarder format.
 * This starts a FreeRTOS task that reads the IMU and prints formatted
 * data lines to stdout (USB serial).
 *
 * @return ESP_OK on success
 */
esp_err_t ei_data_forwarder_start(void);

/**
 * @brief Stop streaming data
 *
 * Stops the data output task.
 *
 * @return ESP_OK on success
 */
esp_err_t ei_data_forwarder_stop(void);

/**
 * @brief Check if the data forwarder is currently streaming
 *
 * @return true if streaming is active
 */
bool ei_data_forwarder_is_streaming(void);

/**
 * @brief Set the streaming frequency
 *
 * @param frequency_hz New frequency in Hz
 * @return ESP_OK on success
 */
esp_err_t ei_data_forwarder_set_frequency(uint32_t frequency_hz);

/**
 * @brief Get current sample count since streaming started
 *
 * @return Number of samples streamed
 */
uint32_t ei_data_forwarder_get_sample_count(void);

/**
 * @brief Deinitialize and free resources
 */
void ei_data_forwarder_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* EI_DATA_FORWARDER_H */
