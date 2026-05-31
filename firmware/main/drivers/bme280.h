/**
 * @file bme280.h
 * @brief BME280 environmental sensor driver (I2C) for SenseCore
 *
 * Provides temperature, humidity, and pressure readings over I2C.
 * On-board BME280 uses address 0x76 (SDO tied to GND).
 */

#ifndef BME280_H
#define BME280_H

#include "esp_err.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BME280_I2C_ADDR_0x76    0x76
#define BME280_I2C_ADDR_0x77    0x77

/**
 * @brief BME280 measurement data (physical units)
 */
typedef struct {
    float temperature_c;    /**< Temperature in degrees Celsius */
    float humidity_pct;     /**< Relative humidity in percent */
    float pressure_hpa;     /**< Atmospheric pressure in hPa */
} bme280_data_t;

/**
 * @brief Initialize BME280 sensor
 * @param sda_gpio I2C SDA GPIO number
 * @param scl_gpio I2C SCL GPIO number
 * @param addr I2C address (BME280_I2C_ADDR_0x76 or BME280_I2C_ADDR_0x77)
 * @return ESP_OK on success
 */
esp_err_t bme280_init(int sda_gpio, int scl_gpio, uint8_t addr);

/**
 * @brief Read temperature, humidity, and pressure
 * @param[out] data Pointer to data structure to fill
 * @return ESP_OK on success
 */
esp_err_t bme280_read(bme280_data_t *data);

/**
 * @brief Set oversampling and filter configuration
 * @param temp_os Temperature oversampling (1, 2, 4, 8, 16)
 * @param hum_os Humidity oversampling
 * @param press_os Pressure oversampling
 * @return ESP_OK on success
 */
esp_err_t bme280_set_oversampling(uint8_t temp_os, uint8_t hum_os, uint8_t press_os);

#ifdef __cplusplus
}
#endif

#endif /* BME280_H */
