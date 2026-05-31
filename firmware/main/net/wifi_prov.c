/**
 * @file wifi_prov.c
 * @brief WiFi provisioning implementation
 *
 * Manages AP/STA lifecycle. On first boot, creates a SoftAP for the
 * web dashboard to configure WiFi. Once credentials are saved, boots
 * into STA mode with automatic AP fallback.
 */

#include "wifi_prov.h"
#include "app/config_manager.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_mac.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include <string.h>
#include <stdio.h>

static const char *TAG = "WIFI_PROV";

#define AP_PASSWORD         "sensecore"
#define AP_MAX_CONNECTIONS  4
#define AP_CHANNEL          6
#define STA_CONNECT_TIMEOUT_MS  30000
#define STA_RETRY_MAX           5
#define STA_RECONNECT_MAX       10  /* Max reconnect attempts before AP fallback */

/* Event bits */
#define WIFI_CONNECTED_BIT  BIT0
#define WIFI_FAIL_BIT       BIT1

static wifi_prov_state_t s_state = WIFI_PROV_STATE_UNCONFIGURED;
static EventGroupHandle_t s_wifi_event_group;
static esp_netif_t *s_netif_sta = NULL;
static esp_netif_t *s_netif_ap = NULL;
static char s_ap_ssid[32] = {0};
static char s_ip_str[16] = {0};
static int s_retry_count = 0;

/* ---------------------------------------------------------------------------
 * Event handler
 * --------------------------------------------------------------------------- */
static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                                int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
        case WIFI_EVENT_STA_START:
            esp_wifi_connect();
            break;
        case WIFI_EVENT_STA_DISCONNECTED:
            if (s_state == WIFI_PROV_STATE_CONNECTING && s_retry_count < STA_RETRY_MAX) {
                s_retry_count++;
                ESP_LOGI(TAG, "STA retry %d/%d", s_retry_count, STA_RETRY_MAX);
                esp_wifi_connect();
            } else if (s_state == WIFI_PROV_STATE_CONNECTED ||
                       s_state == WIFI_PROV_STATE_DISCONNECTED) {
                /* Was connected, lost connection — try to reconnect */
                s_state = WIFI_PROV_STATE_DISCONNECTED;
                s_retry_count++;
                if (s_retry_count <= STA_RECONNECT_MAX) {
                    ESP_LOGW(TAG, "STA disconnected, reconnect %d/%d...",
                             s_retry_count, STA_RECONNECT_MAX);
                    esp_wifi_connect();
                } else {
                    ESP_LOGW(TAG, "STA reconnect failed %d times, enabling AP fallback",
                             STA_RECONNECT_MAX);
                    s_retry_count = 0;
                    /* Enable AP so user can reconfigure */
                    wifi_config_t ap_config = {0};
                    strncpy((char *)ap_config.ap.ssid, s_ap_ssid, sizeof(ap_config.ap.ssid));
                    strncpy((char *)ap_config.ap.password, AP_PASSWORD, sizeof(ap_config.ap.password));
                    ap_config.ap.ssid_len = strlen(s_ap_ssid);
                    ap_config.ap.channel = AP_CHANNEL;
                    ap_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
                    ap_config.ap.max_connection = AP_MAX_CONNECTIONS;
                    esp_wifi_set_config(WIFI_IF_AP, &ap_config);
                    s_state = WIFI_PROV_STATE_AP_ACTIVE;
                    snprintf(s_ip_str, sizeof(s_ip_str), "192.168.4.1");
                    ESP_LOGI(TAG, "AP fallback active: %s", s_ap_ssid);
                }
            } else {
                ESP_LOGW(TAG, "STA connection failed, giving up");
                xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
            }
            break;
        case WIFI_EVENT_AP_STACONNECTED: {
            wifi_event_ap_staconnected_t *event = (wifi_event_ap_staconnected_t *)event_data;
            ESP_LOGI(TAG, "AP client connected (AID=%d)", event->aid);
            break;
        }
        case WIFI_EVENT_AP_STADISCONNECTED: {
            wifi_event_ap_stadisconnected_t *event = (wifi_event_ap_stadisconnected_t *)event_data;
            ESP_LOGI(TAG, "AP client disconnected (AID=%d)", event->aid);
            break;
        }
        default:
            break;
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        snprintf(s_ip_str, sizeof(s_ip_str), IPSTR, IP2STR(&event->ip_info.ip));
        ESP_LOGI(TAG, "STA connected, IP: %s", s_ip_str);
        s_state = WIFI_PROV_STATE_CONNECTED;
        s_retry_count = 0;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

/* ---------------------------------------------------------------------------
 * Generate AP SSID from MAC
 * --------------------------------------------------------------------------- */
static void generate_ap_ssid(void)
{
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(s_ap_ssid, sizeof(s_ap_ssid), "SenseCore-%02X%02X", mac[4], mac[5]);
}

/* ---------------------------------------------------------------------------
 * Start AP mode
 * --------------------------------------------------------------------------- */
static esp_err_t start_ap_mode(void)
{
    ESP_LOGI(TAG, "Starting AP: %s", s_ap_ssid);

    wifi_config_t ap_config = {0};
    strncpy((char *)ap_config.ap.ssid, s_ap_ssid, sizeof(ap_config.ap.ssid));
    strncpy((char *)ap_config.ap.password, AP_PASSWORD, sizeof(ap_config.ap.password));
    ap_config.ap.ssid_len = strlen(s_ap_ssid);
    ap_config.ap.channel = AP_CHANNEL;
    ap_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ap_config.ap.max_connection = AP_MAX_CONNECTIONS;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    /* AP IP is 192.168.4.1 by default */
    snprintf(s_ip_str, sizeof(s_ip_str), "192.168.4.1");
    s_state = WIFI_PROV_STATE_AP_ACTIVE;

    ESP_LOGI(TAG, "AP active: %s (password: %s), IP: %s",
             s_ap_ssid, AP_PASSWORD, s_ip_str);
    return ESP_OK;
}

/* ---------------------------------------------------------------------------
 * Start STA mode with saved credentials
 * --------------------------------------------------------------------------- */
static esp_err_t start_sta_mode(const char *ssid, const char *pass)
{
    ESP_LOGI(TAG, "Connecting to: %s", ssid);
    s_state = WIFI_PROV_STATE_CONNECTING;
    s_retry_count = 0;

    wifi_config_t sta_config = {0};
    strncpy((char *)sta_config.sta.ssid, ssid, sizeof(sta_config.sta.ssid));
    if (pass && pass[0]) {
        strncpy((char *)sta_config.sta.password, pass, sizeof(sta_config.sta.password));
    }

    /* Use APSTA so AP can coexist during provisioning */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    /* Wait for connection or failure */
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
                                            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                                            pdTRUE, pdFALSE,
                                            pdMS_TO_TICKS(STA_CONNECT_TIMEOUT_MS));

    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "STA connected to %s", ssid);
        /* Disable AP after successful STA connection */
        wifi_config_t empty_ap = {0};
        esp_wifi_set_config(WIFI_IF_AP, &empty_ap);
        return ESP_OK;
    }

    ESP_LOGW(TAG, "STA connection failed, falling back to AP");
    s_state = WIFI_PROV_STATE_AP_ACTIVE;
    /* AP is already running in APSTA mode, just generate its config */
    wifi_config_t ap_config = {0};
    strncpy((char *)ap_config.ap.ssid, s_ap_ssid, sizeof(ap_config.ap.ssid));
    strncpy((char *)ap_config.ap.password, AP_PASSWORD, sizeof(ap_config.ap.password));
    ap_config.ap.ssid_len = strlen(s_ap_ssid);
    ap_config.ap.channel = AP_CHANNEL;
    ap_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ap_config.ap.max_connection = AP_MAX_CONNECTIONS;
    esp_wifi_set_config(WIFI_IF_AP, &ap_config);
    snprintf(s_ip_str, sizeof(s_ip_str), "192.168.4.1");

    return ESP_ERR_WIFI_NOT_CONNECT;
}

/* ---------------------------------------------------------------------------
 * Public API
 * --------------------------------------------------------------------------- */

esp_err_t wifi_prov_init(void)
{
    s_wifi_event_group = xEventGroupCreate();
    generate_ap_ssid();

    /* Create netifs */
    s_netif_sta = esp_netif_create_default_wifi_sta();
    s_netif_ap = esp_netif_create_default_wifi_ap();

    /* Init WiFi driver */
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    /* Register event handlers */
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, NULL));

    /* Check for saved credentials */
    const sensecore_config_t *cfg_data = config_manager_get();

    if (cfg_data->wifi_configured && cfg_data->wifi_ssid[0]) {
        return start_sta_mode(cfg_data->wifi_ssid, cfg_data->wifi_pass);
    }

    /* No credentials — start AP for provisioning */
    return start_ap_mode();
}

wifi_prov_state_t wifi_prov_get_state(void)
{
    return s_state;
}

esp_err_t wifi_prov_get_ip(char *buf, size_t len)
{
    if (s_ip_str[0] == '\0') return ESP_ERR_NOT_FOUND;
    strncpy(buf, s_ip_str, len);
    return ESP_OK;
}

const char *wifi_prov_get_ap_ssid(void)
{
    return s_ap_ssid;
}

int8_t wifi_prov_get_rssi(void)
{
    if (s_state != WIFI_PROV_STATE_CONNECTED) return 0;
    wifi_ap_record_t ap_info;
    if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
        return ap_info.rssi;
    }
    return 0;
}

esp_err_t wifi_prov_apply_credentials(const char *ssid, const char *pass)
{
    /* Save to config */
    esp_err_t ret = config_manager_set_wifi(ssid, pass);
    if (ret != ESP_OK) return ret;

    /* Stop current WiFi and reconnect */
    esp_wifi_disconnect();
    esp_wifi_stop();
    vTaskDelay(pdMS_TO_TICKS(500));

    return start_sta_mode(ssid, pass);
}

esp_err_t wifi_prov_start_ap(void)
{
    esp_wifi_disconnect();
    esp_wifi_stop();
    vTaskDelay(pdMS_TO_TICKS(500));
    return start_ap_mode();
}
