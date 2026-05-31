/**
 * @file config_manager.c
 * @brief NVS-backed configuration manager implementation
 */

#include "config_manager.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "nvs.h"
#include <string.h>

static const char *TAG = "CONFIG";

/* NVS namespaces */
#define NVS_NS_WIFI    "wifi"
#define NVS_NS_MQTT    "mqtt"
#define NVS_NS_SENSOR  "sensor"
#define NVS_NS_DASH    "dashboard"

static sensecore_config_t s_config;
static bool s_initialized = false;

/* ---------------------------------------------------------------------------
 * Defaults
 * --------------------------------------------------------------------------- */
static void apply_defaults(void)
{
    memset(&s_config, 0, sizeof(s_config));
    s_config.wifi_configured = false;
    s_config.mqtt_port = 1883;
    strncpy(s_config.mqtt_topic, "sensecore/data", sizeof(s_config.mqtt_topic) - 1);
    s_config.mqtt_enabled = false;
    s_config.imu_odr_hz = 200;
    s_config.anomaly_threshold = 0.5f;
    s_config.confidence_threshold = 0.7f;
    s_config.ws_stream_rate_hz = 10;
}

/* ---------------------------------------------------------------------------
 * NVS helpers
 * --------------------------------------------------------------------------- */
static esp_err_t load_str(nvs_handle_t h, const char *key, char *buf, size_t maxlen)
{
    size_t len = maxlen;
    esp_err_t ret = nvs_get_str(h, key, buf, &len);
    if (ret == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    return ret;
}

static esp_err_t load_u8(nvs_handle_t h, const char *key, uint8_t *val)
{
    return nvs_get_u8(h, key, val);
}

static esp_err_t load_u16(nvs_handle_t h, const char *key, uint16_t *val)
{
    return nvs_get_u16(h, key, val);
}

static esp_err_t load_u32(nvs_handle_t h, const char *key, uint32_t *val)
{
    return nvs_get_u32(h, key, val);
}

/* ---------------------------------------------------------------------------
 * Load from NVS
 * --------------------------------------------------------------------------- */
static void load_wifi_config(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS_WIFI, NVS_READONLY, &h) != ESP_OK) return;

    uint8_t configured = 0;
    if (load_u8(h, "configured", &configured) == ESP_OK && configured) {
        s_config.wifi_configured = true;
        load_str(h, "ssid", s_config.wifi_ssid, sizeof(s_config.wifi_ssid));
        load_str(h, "pass", s_config.wifi_pass, sizeof(s_config.wifi_pass));
    }
    nvs_close(h);
}

static void load_mqtt_config(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS_MQTT, NVS_READONLY, &h) != ESP_OK) return;

    load_str(h, "broker", s_config.mqtt_broker, sizeof(s_config.mqtt_broker));
    load_u16(h, "port", &s_config.mqtt_port);
    load_str(h, "topic", s_config.mqtt_topic, sizeof(s_config.mqtt_topic));
    uint8_t enabled = 0;
    if (load_u8(h, "enabled", &enabled) == ESP_OK) {
        s_config.mqtt_enabled = enabled;
    }
    nvs_close(h);
}

static void load_sensor_config(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS_SENSOR, NVS_READONLY, &h) != ESP_OK) return;

    load_u32(h, "odr_hz", &s_config.imu_odr_hz);

    uint32_t thresh_x1000;
    if (load_u32(h, "anomaly_th", &thresh_x1000) == ESP_OK) {
        s_config.anomaly_threshold = (float)thresh_x1000 / 1000.0f;
    }
    if (load_u32(h, "conf_th", &thresh_x1000) == ESP_OK) {
        s_config.confidence_threshold = (float)thresh_x1000 / 1000.0f;
    }
    nvs_close(h);
}

static void load_dashboard_config(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS_DASH, NVS_READONLY, &h) != ESP_OK) return;

    load_u32(h, "ws_rate", &s_config.ws_stream_rate_hz);
    nvs_close(h);
}

/* ---------------------------------------------------------------------------
 * Save helpers
 * --------------------------------------------------------------------------- */
static esp_err_t save_wifi_to_nvs(void)
{
    nvs_handle_t h;
    esp_err_t ret = nvs_open(NVS_NS_WIFI, NVS_READWRITE, &h);
    if (ret != ESP_OK) return ret;

    nvs_set_u8(h, "configured", s_config.wifi_configured ? 1 : 0);
    nvs_set_str(h, "ssid", s_config.wifi_ssid);
    nvs_set_str(h, "pass", s_config.wifi_pass);
    ret = nvs_commit(h);
    nvs_close(h);
    return ret;
}

static esp_err_t save_mqtt_to_nvs(void)
{
    nvs_handle_t h;
    esp_err_t ret = nvs_open(NVS_NS_MQTT, NVS_READWRITE, &h);
    if (ret != ESP_OK) return ret;

    nvs_set_str(h, "broker", s_config.mqtt_broker);
    nvs_set_u16(h, "port", s_config.mqtt_port);
    nvs_set_str(h, "topic", s_config.mqtt_topic);
    nvs_set_u8(h, "enabled", s_config.mqtt_enabled ? 1 : 0);
    ret = nvs_commit(h);
    nvs_close(h);
    return ret;
}

static esp_err_t save_sensor_to_nvs(void)
{
    nvs_handle_t h;
    esp_err_t ret = nvs_open(NVS_NS_SENSOR, NVS_READWRITE, &h);
    if (ret != ESP_OK) return ret;

    nvs_set_u32(h, "odr_hz", s_config.imu_odr_hz);
    nvs_set_u32(h, "anomaly_th", (uint32_t)(s_config.anomaly_threshold * 1000));
    nvs_set_u32(h, "conf_th", (uint32_t)(s_config.confidence_threshold * 1000));
    ret = nvs_commit(h);
    nvs_close(h);
    return ret;
}

static esp_err_t save_dashboard_to_nvs(void)
{
    nvs_handle_t h;
    esp_err_t ret = nvs_open(NVS_NS_DASH, NVS_READWRITE, &h);
    if (ret != ESP_OK) return ret;

    nvs_set_u32(h, "ws_rate", s_config.ws_stream_rate_hz);
    ret = nvs_commit(h);
    nvs_close(h);
    return ret;
}

/* ---------------------------------------------------------------------------
 * Public API
 * --------------------------------------------------------------------------- */

esp_err_t config_manager_init(void)
{
    if (s_initialized) return ESP_OK;

    apply_defaults();
    load_wifi_config();
    load_mqtt_config();
    load_sensor_config();
    load_dashboard_config();

    s_initialized = true;

    ESP_LOGI(TAG, "Config loaded: WiFi=%s, MQTT=%s, ODR=%luHz, anomaly_th=%.2f",
             s_config.wifi_configured ? s_config.wifi_ssid : "(unconfigured)",
             s_config.mqtt_enabled ? s_config.mqtt_broker : "(disabled)",
             (unsigned long)s_config.imu_odr_hz,
             s_config.anomaly_threshold);
    return ESP_OK;
}

const sensecore_config_t *config_manager_get(void)
{
    return &s_config;
}

esp_err_t config_manager_set_wifi(const char *ssid, const char *pass)
{
    if (!ssid) return ESP_ERR_INVALID_ARG;

    strncpy(s_config.wifi_ssid, ssid, sizeof(s_config.wifi_ssid) - 1);
    s_config.wifi_ssid[sizeof(s_config.wifi_ssid) - 1] = '\0';

    if (pass) {
        strncpy(s_config.wifi_pass, pass, sizeof(s_config.wifi_pass) - 1);
        s_config.wifi_pass[sizeof(s_config.wifi_pass) - 1] = '\0';
    } else {
        s_config.wifi_pass[0] = '\0';
    }

    s_config.wifi_configured = true;
    return save_wifi_to_nvs();
}

esp_err_t config_manager_clear_wifi(void)
{
    s_config.wifi_ssid[0] = '\0';
    s_config.wifi_pass[0] = '\0';
    s_config.wifi_configured = false;
    return save_wifi_to_nvs();
}

esp_err_t config_manager_set_mqtt(const char *broker, uint16_t port,
                                   const char *topic, bool enabled)
{
    if (broker) {
        strncpy(s_config.mqtt_broker, broker, sizeof(s_config.mqtt_broker) - 1);
        s_config.mqtt_broker[sizeof(s_config.mqtt_broker) - 1] = '\0';
    }
    s_config.mqtt_port = port;
    if (topic) {
        strncpy(s_config.mqtt_topic, topic, sizeof(s_config.mqtt_topic) - 1);
        s_config.mqtt_topic[sizeof(s_config.mqtt_topic) - 1] = '\0';
    }
    s_config.mqtt_enabled = enabled;
    return save_mqtt_to_nvs();
}

esp_err_t config_manager_set_sensor(uint32_t odr_hz, float anomaly_thresh,
                                     float conf_thresh)
{
    s_config.imu_odr_hz = odr_hz;
    s_config.anomaly_threshold = anomaly_thresh;
    s_config.confidence_threshold = conf_thresh;
    return save_sensor_to_nvs();
}

esp_err_t config_manager_set_stream_rate(uint32_t hz)
{
    s_config.ws_stream_rate_hz = hz;
    return save_dashboard_to_nvs();
}

esp_err_t config_manager_reset_defaults(void)
{
    /* Erase all config namespaces */
    nvs_handle_t h;
    const char *namespaces[] = { NVS_NS_WIFI, NVS_NS_MQTT, NVS_NS_SENSOR, NVS_NS_DASH };
    for (int i = 0; i < 4; i++) {
        if (nvs_open(namespaces[i], NVS_READWRITE, &h) == ESP_OK) {
            nvs_erase_all(h);
            nvs_commit(h);
            nvs_close(h);
        }
    }

    apply_defaults();
    ESP_LOGI(TAG, "Config reset to factory defaults");
    return ESP_OK;
}
