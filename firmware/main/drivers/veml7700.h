/**
 * @file veml7700.h
 * @brief VEML7700 ambient light sensor driver (I2C) for SenseCore
 *
 * Provides ambient light readings in lux over I2C.
 * Fixed I2C address 0x10.
 */

#ifndef VEML7700_H
#define VEML7700_H

#include "esp_err.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VEML7700_I2C_ADDR   0x10

/**
 * @brief Initialize VEML7700 sensor
 * @param sda_gpio I2C SDA GPIO number
 * @param scl_gpio I2C SCL GPIO number
 * @return ESP_OK on success
 */
esp_err_t veml7700_init(int sda_gpio, int scl_gpio);

/**
 * @brief Read ambient light level
 * @param[out] lux Pointer to store lux value (0–120,000)
 * @return ESP_OK on success
 */
esp_err_t veml7700_read_lux(float *lux);

/**
 * @brief Read raw ALS (ambient light sensor) count
 * @param[out] raw Pointer to store 16-bit raw count
 * @return ESP_OK on success
 */
esp_err_t veml7700_read_raw(uint16_t *raw);

/**
 * @brief Set integration time
 * @param it_ms Integration time in ms (25, 50, 100, 200, 400, 800)
 * @return ESP_OK on success
 */
esp_err_t veml7700_set_integration_time(uint16_t it_ms);

#ifdef __cplusplus
}
#endif

#endif /* VEML7700_H */
