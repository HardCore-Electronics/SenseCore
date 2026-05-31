/**
 * @file spiffs_init.h
 * @brief SPIFFS filesystem mount for SenseCore web dashboard assets
 */

#ifndef SPIFFS_INIT_H
#define SPIFFS_INIT_H

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Mount the SPIFFS partition at /spiffs
 *
 * Uses the "storage" partition from partitions.csv (13MB).
 * Formats on first mount if needed.
 *
 * @return ESP_OK on success
 */
esp_err_t spiffs_init(void);

#ifdef __cplusplus
}
#endif

#endif /* SPIFFS_INIT_H */
