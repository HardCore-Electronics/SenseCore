/**
 * @file mode_manager.c
 * @brief Runtime mode switching implementation
 */

#include "mode_manager.h"
#include "ble/ble_gesture.h"
#include "net/ws_publisher.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "MODE_MGR";

static const char *mode_state_str(mode_state_t s)
{
    switch (s) {
    case MODE_STATE_IDLE:     return "IDLE";
    case MODE_STATE_STARTING: return "STARTING";
    case MODE_STATE_RUNNING:  return "RUNNING";
    case MODE_STATE_STOPPING: return "STOPPING";
    default:                  return "UNKNOWN";
    }
}

/* ---------------------------------------------------------------------------
 * Mode operations table
 * --------------------------------------------------------------------------- */
typedef struct {
    const char *name;
    esp_err_t (*start)(void);
    esp_err_t (*stop)(void);
    bool (*is_running)(void);
} mode_ops_t;

static const mode_ops_t s_mode_ops[] = {
    [APP_MODE_DEMO]    = { "DEMO",    mode_demo_start,    mode_demo_stop,    mode_demo_is_running },
    [APP_MODE_COLLECT] = { "COLLECT", mode_collect_start,  mode_collect_stop,  mode_collect_is_running },
    [APP_MODE_STREAM]  = { "STREAM",  mode_stream_start,   mode_stream_stop,   mode_stream_is_running },
};

#define MODE_OPS_COUNT  (sizeof(s_mode_ops) / sizeof(s_mode_ops[0]))

/* ---------------------------------------------------------------------------
 * Module state
 * --------------------------------------------------------------------------- */
static app_mode_t s_current_mode = APP_MODE_IDLE;
static mode_state_t s_state = MODE_STATE_IDLE;
static SemaphoreHandle_t s_switch_mutex = NULL;
static bool s_ble_initialized = false;

/* ---------------------------------------------------------------------------
 * Implementation
 * --------------------------------------------------------------------------- */

esp_err_t mode_manager_init(void)
{
    s_switch_mutex = xSemaphoreCreateMutex();
    if (s_switch_mutex == NULL) {
        ESP_LOGE(TAG, "Failed to create mutex");
        return ESP_ERR_NO_MEM;
    }

    s_current_mode = APP_MODE_IDLE;
    s_state = MODE_STATE_IDLE;
    ESP_LOGI(TAG, "Mode manager initialized");
    return ESP_OK;
}

esp_err_t mode_manager_switch(app_mode_t new_mode)
{
    if (xSemaphoreTake(s_switch_mutex, pdMS_TO_TICKS(5000)) != pdTRUE) {
        ESP_LOGE(TAG, "Mode switch timeout (mutex held)");
        return ESP_ERR_TIMEOUT;
    }

    esp_err_t ret = ESP_OK;

    /* Skip if already in requested mode */
    if (new_mode == s_current_mode) {
        ESP_LOGI(TAG, "Already in %s mode",
                 new_mode >= 0 ? s_mode_ops[new_mode].name : "IDLE");
        xSemaphoreGive(s_switch_mutex);
        return ESP_OK;
    }

    /* --- Stop current mode --- */
    if (s_current_mode >= 0 && (int)s_current_mode < (int)MODE_OPS_COUNT) {
        s_state = MODE_STATE_STOPPING;
        ESP_LOGI(TAG, "Stopping %s mode", s_mode_ops[s_current_mode].name);

        ret = s_mode_ops[s_current_mode].stop();
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Mode stop returned %s (continuing)",
                     esp_err_to_name(ret));
        }

        /* Deinit BLE if leaving DEMO mode */
        if (s_current_mode == APP_MODE_DEMO && s_ble_initialized) {
            ESP_LOGI(TAG, "Deinitializing BLE (leaving DEMO)");
            ble_gesture_deinit();
            s_ble_initialized = false;
        }
    }

    /* --- Start new mode --- */
    if (new_mode >= 0 && (int)new_mode < (int)MODE_OPS_COUNT) {
        s_state = MODE_STATE_STARTING;

        /* Init BLE if entering DEMO mode */
        if (new_mode == APP_MODE_DEMO && !s_ble_initialized) {
            ESP_LOGI(TAG, "Initializing BLE (entering DEMO)");
            esp_err_t ble_ret = ble_gesture_init();
            if (ble_ret == ESP_OK) {
                s_ble_initialized = true;
            } else {
                ESP_LOGW(TAG, "BLE init failed (non-fatal): %s",
                         esp_err_to_name(ble_ret));
            }
        }

        ESP_LOGI(TAG, "Starting %s mode", s_mode_ops[new_mode].name);
        ret = s_mode_ops[new_mode].start();

        if (ret == ESP_OK) {
            s_current_mode = new_mode;
            s_state = MODE_STATE_RUNNING;
            ESP_LOGI(TAG, "Mode switched to %s", s_mode_ops[new_mode].name);
        } else {
            ESP_LOGE(TAG, "Failed to start %s: %s",
                     s_mode_ops[new_mode].name, esp_err_to_name(ret));
            s_current_mode = APP_MODE_IDLE;
            s_state = MODE_STATE_IDLE;
        }
    } else {
        /* new_mode is IDLE */
        s_current_mode = APP_MODE_IDLE;
        s_state = MODE_STATE_IDLE;
        ESP_LOGI(TAG, "Mode set to IDLE");
    }

    /* Notify WebSocket clients of mode change */
    ws_publisher_push_mode(
        s_current_mode >= 0 ? s_mode_ops[s_current_mode].name : "IDLE",
        mode_state_str(s_state));

    xSemaphoreGive(s_switch_mutex);
    return ret;
}

app_mode_t mode_manager_get_current(void)
{
    return s_current_mode;
}

mode_state_t mode_manager_get_state(void)
{
    return s_state;
}
