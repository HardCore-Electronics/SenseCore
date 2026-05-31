/**
 * @file ws_publisher.c
 * @brief WebSocket publisher implementation
 *
 * Manages connected WebSocket clients and broadcasts JSON data frames.
 * Uses async send to avoid blocking sensor tasks.
 *
 * WebSocket frames (short keys for minimal overhead):
 *   IMU:   {"t":"imu","ax":0.01,"ay":-0.003,"az":0.998,"rms":0.023}
 *   Infer: {"t":"inf","g":"WAVE","c":0.92,"a":0.12}
 *   Env:   {"t":"env","temp":24.8,"hum":45.2,"lux":320}
 *   Mode:  {"t":"mode","mode":"STREAM","state":"RUNNING"}
 */

#include "ws_publisher.h"
#include "app/config_manager.h"
#include "esp_log.h"
#include "esp_timer.h"
#include <string.h>
#include <math.h>
#include <unistd.h>   /* close() for the lwip socket fd */

static const char *TAG = "WS_PUB";

/* Max simultaneous WebSocket clients */
#define WS_MAX_CLIENTS  4

/* ---------------------------------------------------------------------------
 * Module state
 * --------------------------------------------------------------------------- */
static httpd_handle_t s_server = NULL;
static int s_client_fds[WS_MAX_CLIENTS];
static int s_client_count = 0;
static int64_t s_last_imu_send_us = 0;

/* ---------------------------------------------------------------------------
 * Client management
 * --------------------------------------------------------------------------- */

static void add_client(int fd)
{
    if (s_client_count >= WS_MAX_CLIENTS) {
        ESP_LOGW(TAG, "Max WS clients reached, rejecting fd=%d", fd);
        return;
    }
    s_client_fds[s_client_count++] = fd;
    ESP_LOGI(TAG, "WS client connected (fd=%d, total=%d)", fd, s_client_count);
}

static void remove_client(int fd)
{
    for (int i = 0; i < s_client_count; i++) {
        if (s_client_fds[i] == fd) {
            s_client_fds[i] = s_client_fds[s_client_count - 1];
            s_client_count--;
            ESP_LOGI(TAG, "WS client disconnected (fd=%d, total=%d)", fd, s_client_count);
            return;
        }
    }
}

/* ---------------------------------------------------------------------------
 * Broadcast to all clients
 * --------------------------------------------------------------------------- */
static void broadcast(const char *json, size_t len)
{
    if (s_client_count == 0 || s_server == NULL) return;

    httpd_ws_frame_t frame = {
        .type = HTTPD_WS_TYPE_TEXT,
        .payload = (uint8_t *)json,
        .len = len,
    };

    for (int i = s_client_count - 1; i >= 0; i--) {
        esp_err_t ret = httpd_ws_send_frame_async(s_server, s_client_fds[i], &frame);
        if (ret != ESP_OK) {
            ESP_LOGD(TAG, "Send failed to fd=%d: %s, removing",
                     s_client_fds[i], esp_err_to_name(ret));
            remove_client(s_client_fds[i]);
        }
    }
}

/* ---------------------------------------------------------------------------
 * WebSocket handler (registered as /ws URI)
 * --------------------------------------------------------------------------- */
static esp_err_t ws_handler(httpd_req_t *req)
{
    /* Handle WebSocket handshake */
    if (req->method == HTTP_GET) {
        int fd = httpd_req_to_sockfd(req);
        add_client(fd);
        return ESP_OK;
    }

    /* Handle incoming frames (client commands) */
    httpd_ws_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.type = HTTPD_WS_TYPE_TEXT;

    /* Get frame length */
    esp_err_t ret = httpd_ws_recv_frame(req, &frame, 0);
    if (ret != ESP_OK) return ret;

    if (frame.len > 0 && frame.len < 256) {
        uint8_t buf[256];
        frame.payload = buf;
        ret = httpd_ws_recv_frame(req, &frame, frame.len);
        if (ret == ESP_OK) {
            buf[frame.len] = '\0';
            ESP_LOGD(TAG, "WS recv: %s", (char *)buf);
            /* Client commands handled here in future (subscribe, set_rate) */
        }
    }

    return ESP_OK;
}

/* Callback when a client socket closes */
static void ws_close_handler(httpd_handle_t hd, int sockfd)
{
    remove_client(sockfd);
    close(sockfd);
}

/* ---------------------------------------------------------------------------
 * Public API
 * --------------------------------------------------------------------------- */

esp_err_t ws_publisher_init(httpd_handle_t server)
{
    if (server == NULL) return ESP_ERR_INVALID_ARG;

    s_server = server;
    s_client_count = 0;
    memset(s_client_fds, -1, sizeof(s_client_fds));

    /* Register WebSocket URI */
    httpd_uri_t ws_uri = {
        .uri = "/ws",
        .method = HTTP_GET,
        .handler = ws_handler,
        .is_websocket = true,
    };
    esp_err_t ret = httpd_register_uri_handler(server, &ws_uri);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register /ws: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Register close callback to track disconnections */
    httpd_register_err_handler(server, HTTPD_408_REQ_TIMEOUT, NULL);

    ESP_LOGI(TAG, "WebSocket publisher initialized at /ws");
    return ESP_OK;
}

void ws_publisher_push_imu(const icm42688_data_t *data)
{
    if (s_client_count == 0 || data == NULL) return;

    /* Throttle to configured stream rate */
    const sensecore_config_t *cfg = config_manager_get();
    int64_t now = esp_timer_get_time();
    int64_t interval_us = 1000000 / cfg->ws_stream_rate_hz;

    if ((now - s_last_imu_send_us) < interval_us) return;
    s_last_imu_send_us = now;

    float rms = sqrtf(data->ax * data->ax + data->ay * data->ay + data->az * data->az);

    char buf[192];
    int len = snprintf(buf, sizeof(buf),
        "{\"t\":\"imu\",\"ax\":%.4f,\"ay\":%.4f,\"az\":%.4f,"
        "\"gx\":%.2f,\"gy\":%.2f,\"gz\":%.2f,\"rms\":%.4f}",
        data->ax, data->ay, data->az,
        data->gx, data->gy, data->gz, rms);

    if (len > 0) broadcast(buf, len);
}

void ws_publisher_push_inference(const ei_inference_result_t *result)
{
    if (s_client_count == 0 || result == NULL) return;

    const char *gesture_short[] = { "IDLE", "WAVE", "CIRCLE", "PUNCH" };
    const char *g = (result->gesture >= 0 && result->gesture < GESTURE_COUNT)
                    ? gesture_short[result->gesture] : "UNKNOWN";

    char buf[128];
    int len = snprintf(buf, sizeof(buf),
        "{\"t\":\"inf\",\"g\":\"%s\",\"c\":%.3f,\"a\":%.3f}",
        g, result->confidence, result->anomaly_score);

    if (len > 0) broadcast(buf, len);
}

void ws_publisher_push_env(const bme280_data_t *env, float lux)
{
    if (s_client_count == 0) return;

    char buf[128];
    int len;

    if (env) {
        len = snprintf(buf, sizeof(buf),
            "{\"t\":\"env\",\"temp\":%.1f,\"hum\":%.1f,\"pres\":%.1f,\"lux\":%.1f}",
            env->temperature_c, env->humidity_pct, env->pressure_hpa, lux);
    } else {
        len = snprintf(buf, sizeof(buf),
            "{\"t\":\"env\",\"lux\":%.1f}", lux);
    }

    if (len > 0) broadcast(buf, len);
}

void ws_publisher_push_mode(const char *mode, const char *state)
{
    if (s_client_count == 0) return;

    char buf[96];
    int len = snprintf(buf, sizeof(buf),
        "{\"t\":\"mode\",\"mode\":\"%s\",\"state\":\"%s\"}",
        mode ? mode : "IDLE", state ? state : "IDLE");

    if (len > 0) broadcast(buf, len);
}
