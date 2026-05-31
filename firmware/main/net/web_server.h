/**
 * @file web_server.h
 * @brief HTTP/WebSocket server for SenseCore web dashboard
 *
 * Serves static files from SPIFFS and provides REST API + WebSocket
 * for real-time monitoring and control from a browser.
 */

#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include "esp_err.h"
#include "esp_http_server.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Start the web server on port 80
 *
 * Registers all URI handlers: static files, REST API, WebSocket.
 * Call after WiFi is connected or AP is active.
 *
 * @return ESP_OK on success
 */
esp_err_t web_server_init(void);

/**
 * @brief Stop the web server
 */
esp_err_t web_server_stop(void);

/**
 * @brief Get the httpd handle (for WebSocket publisher)
 */
httpd_handle_t web_server_get_handle(void);

#ifdef __cplusplus
}
#endif

#endif /* WEB_SERVER_H */
