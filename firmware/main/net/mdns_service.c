/**
 * @file mdns_service.c
 * @brief mDNS service implementation
 */

#include "mdns_service.h"
#include "esp_log.h"
#include "mdns.h"

static const char *TAG = "MDNS";

esp_err_t mdns_service_init(void)
{
    esp_err_t ret = mdns_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "mDNS init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    mdns_hostname_set("sensecore");
    mdns_instance_name_set("SenseCore Vibration Monitor");

    /* Register HTTP service so browsers can discover us */
    mdns_service_add("SenseCore Web", "_http", "_tcp", 80, NULL, 0);

    ESP_LOGI(TAG, "mDNS started: http://sensecore.local");
    return ESP_OK;
}
