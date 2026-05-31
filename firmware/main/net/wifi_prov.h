/**
 * @file wifi_prov.h
 * @brief WiFi provisioning for SenseCore
 *
 * First boot: creates AP "SenseCore-XXXX" for configuration.
 * After credentials saved: connects as STA, falls back to AP on failure.
 */

#ifndef WIFI_PROV_H
#define WIFI_PROV_H

#include "esp_err.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WIFI_PROV_STATE_UNCONFIGURED,   /**< No credentials in NVS */
    WIFI_PROV_STATE_AP_ACTIVE,      /**< SoftAP running for provisioning */
    WIFI_PROV_STATE_CONNECTING,     /**< Attempting STA connection */
    WIFI_PROV_STATE_CONNECTED,      /**< STA connected, IP obtained */
    WIFI_PROV_STATE_DISCONNECTED,   /**< Was connected, lost connection */
} wifi_prov_state_t;

/**
 * @brief Initialize WiFi provisioning
 *
 * Reads config_manager for saved credentials.
 * If configured: attempts STA connection, falls back to AP after timeout.
 * If unconfigured: starts AP immediately.
 */
esp_err_t wifi_prov_init(void);

/**
 * @brief Get current WiFi state
 */
wifi_prov_state_t wifi_prov_get_state(void);

/**
 * @brief Get current IP address as string
 * @param buf Buffer to write IP (at least 16 bytes)
 * @param len Buffer length
 * @return ESP_OK if connected and IP available
 */
esp_err_t wifi_prov_get_ip(char *buf, size_t len);

/**
 * @brief Get the AP SSID (SenseCore-XXXX)
 */
const char *wifi_prov_get_ap_ssid(void);

/**
 * @brief Get WiFi RSSI (signal strength)
 * @return RSSI in dBm, or 0 if not connected
 */
int8_t wifi_prov_get_rssi(void);

/**
 * @brief Apply new WiFi credentials and reconnect
 *
 * Saves to config_manager, stops current connection, reconnects as STA.
 */
esp_err_t wifi_prov_apply_credentials(const char *ssid, const char *pass);

/**
 * @brief Force switch to AP mode (for reconfiguration)
 */
esp_err_t wifi_prov_start_ap(void);

#ifdef __cplusplus
}
#endif

#endif /* WIFI_PROV_H */
