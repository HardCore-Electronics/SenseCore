/**
 * @file config_manager.h
 * @brief Centralized NVS-backed configuration for SenseCore
 *
 * Stores WiFi credentials, MQTT settings, sensor parameters, and
 * dashboard preferences in NVS flash. Provides getters/setters
 * with automatic persistence.
 */

#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H

#include "esp_err.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Complete device configuration
 */
typedef struct {
    /* WiFi */
    char wifi_ssid[33];
    char wifi_pass[65];
    bool wifi_configured;

    /* MQTT */
    char mqtt_broker[128];
    uint16_t mqtt_port;
    char mqtt_topic[64];
    bool mqtt_enabled;

    /* Sensor */
    uint32_t imu_odr_hz;
    float anomaly_threshold;
    float confidence_threshold;

    /* Dashboard */
    uint32_t ws_stream_rate_hz;
} sensecore_config_t;

/**
 * @brief Initialize config manager, load from NVS or apply defaults
 */
esp_err_t config_manager_init(void);

/**
 * @brief Get read-only pointer to current config
 */
const sensecore_config_t *config_manager_get(void);

/**
 * @brief Set WiFi credentials and save to NVS
 */
esp_err_t config_manager_set_wifi(const char *ssid, const char *pass);

/**
 * @brief Clear WiFi credentials from NVS
 */
esp_err_t config_manager_clear_wifi(void);

/**
 * @brief Set MQTT settings and save to NVS
 */
esp_err_t config_manager_set_mqtt(const char *broker, uint16_t port,
                                   const char *topic, bool enabled);

/**
 * @brief Set sensor parameters and save to NVS
 */
esp_err_t config_manager_set_sensor(uint32_t odr_hz, float anomaly_thresh,
                                     float conf_thresh);

/**
 * @brief Set dashboard stream rate and save to NVS
 */
esp_err_t config_manager_set_stream_rate(uint32_t hz);

/**
 * @brief Reset all config to factory defaults
 */
esp_err_t config_manager_reset_defaults(void);

#ifdef __cplusplus
}
#endif

#endif /* CONFIG_MANAGER_H */
