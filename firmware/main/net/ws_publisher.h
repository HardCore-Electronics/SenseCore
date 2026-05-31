/**
 * @file ws_publisher.h
 * @brief WebSocket real-time data publisher for SenseCore dashboard
 *
 * Broadcasts sensor data to connected WebSocket clients.
 * Decouples data production (sensor tasks) from network transmission.
 */

#ifndef WS_PUBLISHER_H
#define WS_PUBLISHER_H

#include "esp_err.h"
#include "esp_http_server.h"
#include "drivers/icm42688.h"
#include "drivers/bme280.h"
#include "edge_impulse/ei_inference.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize WebSocket publisher and register /ws endpoint
 *
 * @param server HTTP server handle from web_server_init()
 * @return ESP_OK on success
 */
esp_err_t ws_publisher_init(httpd_handle_t server);

/**
 * @brief Push IMU data for broadcast (decimated internally to stream rate)
 */
void ws_publisher_push_imu(const icm42688_data_t *data);

/**
 * @brief Push inference result for broadcast
 */
void ws_publisher_push_inference(const ei_inference_result_t *result);

/**
 * @brief Push environmental data for broadcast
 */
void ws_publisher_push_env(const bme280_data_t *env, float lux);

/**
 * @brief Push mode change notification
 */
void ws_publisher_push_mode(const char *mode, const char *state);

#ifdef __cplusplus
}
#endif

#endif /* WS_PUBLISHER_H */
