/**
 * @file web_server.c
 * @brief HTTP server with REST API and SPIFFS static file serving
 *
 * REST API:
 *   GET  /api/status       — System overview (mode, WiFi, heap, sensors)
 *   GET  /api/sensors      — One-shot sensor readings
 *   GET  /api/mode         — Current mode + state
 *   POST /api/mode         — Switch mode: {"mode":"STREAM"}
 *   GET  /api/config       — All configuration
 *   POST /api/config/wifi  — Set WiFi credentials
 *   POST /api/config/mqtt  — Set MQTT settings
 *   POST /api/config/sensor — Set sensor parameters
 *   POST /api/config/reset — Factory reset
 *
 * Static files served from /spiffs/ (index.html, app.js, style.css)
 * WebSocket endpoint at /ws (handled by ws_publisher in Phase 4)
 */

#include "web_server.h"
#include "app/config_manager.h"
#include "app/mode_manager.h"
#include "app/app_modes.h"
#include "net/wifi_prov.h"
#include "drivers/icm42688.h"
#include "drivers/bme280.h"
#include "drivers/veml7700.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "cJSON.h"
#include <string.h>
#include <sys/stat.h>
#include <math.h>

static const char *TAG = "WEB_SRV";

static httpd_handle_t s_server = NULL;

/* ---------------------------------------------------------------------------
 * Helpers
 * --------------------------------------------------------------------------- */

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

static const char *mode_name_str(app_mode_t m)
{
    switch (m) {
    case APP_MODE_DEMO:    return "DEMO";
    case APP_MODE_COLLECT: return "COLLECT";
    case APP_MODE_STREAM:  return "STREAM";
    default:               return "IDLE";
    }
}

static app_mode_t mode_from_str(const char *s)
{
    if (strcasecmp(s, "DEMO") == 0)    return APP_MODE_DEMO;
    if (strcasecmp(s, "COLLECT") == 0) return APP_MODE_COLLECT;
    if (strcasecmp(s, "STREAM") == 0)  return APP_MODE_STREAM;
    if (strcasecmp(s, "IDLE") == 0)    return APP_MODE_IDLE;
    return APP_MODE_IDLE;
}

/** Read POST body into a stack buffer, return cJSON or NULL */
static cJSON *read_json_body(httpd_req_t *req, char *buf, size_t buflen)
{
    int len = httpd_req_recv(req, buf, buflen - 1);
    if (len <= 0) return NULL;
    buf[len] = '\0';
    return cJSON_Parse(buf);
}

/** Send a JSON response with status code */
static esp_err_t send_json(httpd_req_t *req, int status, const char *json)
{
    httpd_resp_set_status(req, status == 200 ? "200 OK" :
                               status == 202 ? "202 Accepted" :
                               status == 400 ? "400 Bad Request" :
                               status == 409 ? "409 Conflict" :
                               "500 Internal Server Error");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    return httpd_resp_sendstr(req, json);
}

static esp_err_t send_json_obj(httpd_req_t *req, int status, cJSON *obj)
{
    char *str = cJSON_PrintUnformatted(obj);
    esp_err_t ret = send_json(req, status, str);
    cJSON_free(str);
    cJSON_Delete(obj);
    return ret;
}

/* ---------------------------------------------------------------------------
 * REST: GET /api/status
 * --------------------------------------------------------------------------- */
static esp_err_t handle_get_status(httpd_req_t *req)
{
    cJSON *root = cJSON_CreateObject();

    /* Mode */
    cJSON_AddStringToObject(root, "mode", mode_name_str(mode_manager_get_current()));
    cJSON_AddStringToObject(root, "mode_state", mode_state_str(mode_manager_get_state()));
    cJSON_AddNumberToObject(root, "uptime_s",
                            (double)(esp_timer_get_time() / 1000000));

    /* WiFi */
    cJSON *wifi = cJSON_AddObjectToObject(root, "wifi");
    wifi_prov_state_t ws = wifi_prov_get_state();
    cJSON_AddStringToObject(wifi, "state",
        ws == WIFI_PROV_STATE_CONNECTED ? "CONNECTED" :
        ws == WIFI_PROV_STATE_AP_ACTIVE ? "AP_ACTIVE" :
        ws == WIFI_PROV_STATE_CONNECTING ? "CONNECTING" : "DISCONNECTED");

    const sensecore_config_t *cfg = config_manager_get();
    if (cfg->wifi_configured) {
        cJSON_AddStringToObject(wifi, "ssid", cfg->wifi_ssid);
    }
    char ip[16] = {0};
    wifi_prov_get_ip(ip, sizeof(ip));
    cJSON_AddStringToObject(wifi, "ip", ip);
    cJSON_AddNumberToObject(wifi, "rssi", wifi_prov_get_rssi());

    if (ws == WIFI_PROV_STATE_AP_ACTIVE) {
        cJSON_AddStringToObject(wifi, "ap_ssid", wifi_prov_get_ap_ssid());
    }

    /* System */
    cJSON_AddNumberToObject(root, "heap_free",
                            (double)esp_get_free_heap_size());
    cJSON_AddNumberToObject(root, "psram_free",
                            (double)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

    /* Sensor health */
    cJSON_AddBoolToObject(root, "imu_connected", icm42688_is_connected());
    cJSON_AddStringToObject(root, "firmware_version", "1.1.0");

    return send_json_obj(req, 200, root);
}

/* ---------------------------------------------------------------------------
 * REST: GET /api/sensors
 * --------------------------------------------------------------------------- */
static esp_err_t handle_get_sensors(httpd_req_t *req)
{
    cJSON *root = cJSON_CreateObject();

    /* IMU */
    icm42688_data_t imu;
    if (icm42688_read_scaled(&imu) == ESP_OK) {
        cJSON *j_imu = cJSON_AddObjectToObject(root, "imu");
        cJSON_AddNumberToObject(j_imu, "ax", imu.ax);
        cJSON_AddNumberToObject(j_imu, "ay", imu.ay);
        cJSON_AddNumberToObject(j_imu, "az", imu.az);
        cJSON_AddNumberToObject(j_imu, "gx", imu.gx);
        cJSON_AddNumberToObject(j_imu, "gy", imu.gy);
        cJSON_AddNumberToObject(j_imu, "gz", imu.gz);
        cJSON_AddNumberToObject(j_imu, "temp", imu.temp);

        /* RMS vibration (accel magnitude) */
        float rms = sqrtf(imu.ax * imu.ax + imu.ay * imu.ay + imu.az * imu.az);
        cJSON_AddNumberToObject(root, "rms_vibration", rms);
    }

    /* Environmental */
    bme280_data_t env;
    if (bme280_read(&env) == ESP_OK) {
        cJSON *j_env = cJSON_AddObjectToObject(root, "env");
        cJSON_AddNumberToObject(j_env, "temperature_c", env.temperature_c);
        cJSON_AddNumberToObject(j_env, "humidity_pct", env.humidity_pct);
        cJSON_AddNumberToObject(j_env, "pressure_hpa", env.pressure_hpa);
    }

    /* Light */
    float lux;
    if (veml7700_read_lux(&lux) == ESP_OK) {
        cJSON *j_light = cJSON_AddObjectToObject(root, "light");
        cJSON_AddNumberToObject(j_light, "lux", lux);
    }

    return send_json_obj(req, 200, root);
}

/* ---------------------------------------------------------------------------
 * REST: GET /api/mode
 * --------------------------------------------------------------------------- */
static esp_err_t handle_get_mode(httpd_req_t *req)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "mode", mode_name_str(mode_manager_get_current()));
    cJSON_AddStringToObject(root, "state", mode_state_str(mode_manager_get_state()));
    return send_json_obj(req, 200, root);
}

/* ---------------------------------------------------------------------------
 * REST: POST /api/mode  — {"mode":"STREAM"}
 * --------------------------------------------------------------------------- */
static esp_err_t handle_post_mode(httpd_req_t *req)
{
    char buf[128];
    cJSON *body = read_json_body(req, buf, sizeof(buf));
    if (!body) {
        return send_json(req, 400, "{\"error\":\"Invalid JSON\"}");
    }

    cJSON *j_mode = cJSON_GetObjectItem(body, "mode");
    if (!j_mode || !cJSON_IsString(j_mode)) {
        cJSON_Delete(body);
        return send_json(req, 400, "{\"error\":\"Missing 'mode' field\"}");
    }

    app_mode_t from = mode_manager_get_current();
    app_mode_t to = mode_from_str(j_mode->valuestring);
    cJSON_Delete(body);

    if (mode_manager_get_state() == MODE_STATE_STOPPING ||
        mode_manager_get_state() == MODE_STATE_STARTING) {
        return send_json(req, 409, "{\"error\":\"Mode switch in progress\"}");
    }

    /* Do the switch (blocking — takes up to ~2s) */
    esp_err_t ret = mode_manager_switch(to);

    cJSON *resp = cJSON_CreateObject();
    if (ret == ESP_OK) {
        cJSON_AddStringToObject(resp, "status", "ok");
        cJSON_AddStringToObject(resp, "from", mode_name_str(from));
        cJSON_AddStringToObject(resp, "to", mode_name_str(to));
        return send_json_obj(req, 200, resp);
    } else {
        cJSON_AddStringToObject(resp, "error", esp_err_to_name(ret));
        return send_json_obj(req, 500, resp);
    }
}

/* ---------------------------------------------------------------------------
 * REST: GET /api/config
 * --------------------------------------------------------------------------- */
static esp_err_t handle_get_config(httpd_req_t *req)
{
    const sensecore_config_t *cfg = config_manager_get();
    cJSON *root = cJSON_CreateObject();

    cJSON *wifi = cJSON_AddObjectToObject(root, "wifi");
    cJSON_AddStringToObject(wifi, "ssid", cfg->wifi_ssid);
    cJSON_AddBoolToObject(wifi, "configured", cfg->wifi_configured);

    cJSON *mqtt = cJSON_AddObjectToObject(root, "mqtt");
    cJSON_AddStringToObject(mqtt, "broker", cfg->mqtt_broker);
    cJSON_AddNumberToObject(mqtt, "port", cfg->mqtt_port);
    cJSON_AddStringToObject(mqtt, "topic", cfg->mqtt_topic);
    cJSON_AddBoolToObject(mqtt, "enabled", cfg->mqtt_enabled);

    cJSON *sensor = cJSON_AddObjectToObject(root, "sensor");
    cJSON_AddNumberToObject(sensor, "odr_hz", cfg->imu_odr_hz);
    cJSON_AddNumberToObject(sensor, "anomaly_threshold", cfg->anomaly_threshold);
    cJSON_AddNumberToObject(sensor, "confidence_threshold", cfg->confidence_threshold);

    cJSON *dash = cJSON_AddObjectToObject(root, "dashboard");
    cJSON_AddNumberToObject(dash, "ws_stream_rate_hz", cfg->ws_stream_rate_hz);

    return send_json_obj(req, 200, root);
}

/* ---------------------------------------------------------------------------
 * REST: POST /api/config/wifi  — {"ssid":"...", "password":"..."}
 * --------------------------------------------------------------------------- */
static esp_err_t handle_post_config_wifi(httpd_req_t *req)
{
    char buf[256];
    cJSON *body = read_json_body(req, buf, sizeof(buf));
    if (!body) {
        return send_json(req, 400, "{\"error\":\"Invalid JSON\"}");
    }

    cJSON *j_ssid = cJSON_GetObjectItem(body, "ssid");
    cJSON *j_pass = cJSON_GetObjectItem(body, "password");

    if (!j_ssid || !cJSON_IsString(j_ssid)) {
        cJSON_Delete(body);
        return send_json(req, 400, "{\"error\":\"Missing 'ssid'\"}");
    }

    const char *pass = (j_pass && cJSON_IsString(j_pass)) ? j_pass->valuestring : "";

    esp_err_t ret = wifi_prov_apply_credentials(j_ssid->valuestring, pass);
    cJSON_Delete(body);

    if (ret == ESP_OK) {
        return send_json(req, 200, "{\"status\":\"connected\"}");
    } else {
        char resp[128];
        snprintf(resp, sizeof(resp),
                 "{\"error\":\"Connection failed: %s\"}", esp_err_to_name(ret));
        return send_json(req, 500, resp);
    }
}

/* ---------------------------------------------------------------------------
 * REST: POST /api/config/mqtt  — {"broker":"...", "port":1883, "topic":"...", "enabled":true}
 * --------------------------------------------------------------------------- */
static esp_err_t handle_post_config_mqtt(httpd_req_t *req)
{
    char buf[384];
    cJSON *body = read_json_body(req, buf, sizeof(buf));
    if (!body) {
        return send_json(req, 400, "{\"error\":\"Invalid JSON\"}");
    }

    const sensecore_config_t *cfg = config_manager_get();
    const char *broker = cfg->mqtt_broker;
    uint16_t port = cfg->mqtt_port;
    const char *topic = cfg->mqtt_topic;
    bool enabled = cfg->mqtt_enabled;

    cJSON *j;
    if ((j = cJSON_GetObjectItem(body, "broker")) && cJSON_IsString(j)) broker = j->valuestring;
    if ((j = cJSON_GetObjectItem(body, "port")) && cJSON_IsNumber(j)) port = (uint16_t)j->valuedouble;
    if ((j = cJSON_GetObjectItem(body, "topic")) && cJSON_IsString(j)) topic = j->valuestring;
    if ((j = cJSON_GetObjectItem(body, "enabled")) && cJSON_IsBool(j)) enabled = cJSON_IsTrue(j);

    esp_err_t ret = config_manager_set_mqtt(broker, port, topic, enabled);
    cJSON_Delete(body);

    return send_json(req, ret == ESP_OK ? 200 : 500,
                     ret == ESP_OK ? "{\"status\":\"saved\"}" : "{\"error\":\"Save failed\"}");
}

/* ---------------------------------------------------------------------------
 * REST: POST /api/config/sensor  — {"odr_hz":200, "anomaly_threshold":0.5, "confidence_threshold":0.7}
 * --------------------------------------------------------------------------- */
static esp_err_t handle_post_config_sensor(httpd_req_t *req)
{
    char buf[256];
    cJSON *body = read_json_body(req, buf, sizeof(buf));
    if (!body) {
        return send_json(req, 400, "{\"error\":\"Invalid JSON\"}");
    }

    const sensecore_config_t *cfg = config_manager_get();
    uint32_t odr = cfg->imu_odr_hz;
    float anomaly_th = cfg->anomaly_threshold;
    float conf_th = cfg->confidence_threshold;

    cJSON *j;
    if ((j = cJSON_GetObjectItem(body, "odr_hz")) && cJSON_IsNumber(j)) odr = (uint32_t)j->valuedouble;
    if ((j = cJSON_GetObjectItem(body, "anomaly_threshold")) && cJSON_IsNumber(j)) anomaly_th = (float)j->valuedouble;
    if ((j = cJSON_GetObjectItem(body, "confidence_threshold")) && cJSON_IsNumber(j)) conf_th = (float)j->valuedouble;

    esp_err_t ret = config_manager_set_sensor(odr, anomaly_th, conf_th);
    cJSON_Delete(body);

    return send_json(req, ret == ESP_OK ? 200 : 500,
                     ret == ESP_OK ? "{\"status\":\"saved\"}" : "{\"error\":\"Save failed\"}");
}

/* ---------------------------------------------------------------------------
 * REST: POST /api/config/reset
 * --------------------------------------------------------------------------- */
static esp_err_t handle_post_config_reset(httpd_req_t *req)
{
    config_manager_reset_defaults();
    return send_json(req, 200, "{\"status\":\"reset\",\"message\":\"Reboot to apply\"}");
}

/* ---------------------------------------------------------------------------
 * Static file serving from SPIFFS
 * --------------------------------------------------------------------------- */

static const struct {
    const char *uri;
    const char *path;
    const char *content_type;
} s_static_files[] = {
    { "/",           "/spiffs/index.html", "text/html" },
    { "/index.html", "/spiffs/index.html", "text/html" },
    { "/app.js",     "/spiffs/app.js",     "application/javascript" },
    { "/style.css",  "/spiffs/style.css",  "text/css" },
    { "/favicon.ico","/spiffs/favicon.ico", "image/x-icon" },
};

#define STATIC_FILES_COUNT  (sizeof(s_static_files) / sizeof(s_static_files[0]))

static esp_err_t handle_static_file(httpd_req_t *req)
{
    /* Find matching file entry */
    const char *filepath = NULL;
    const char *content_type = "text/plain";

    for (int i = 0; i < STATIC_FILES_COUNT; i++) {
        if (strcmp(req->uri, s_static_files[i].uri) == 0) {
            filepath = s_static_files[i].path;
            content_type = s_static_files[i].content_type;
            break;
        }
    }

    if (!filepath) {
        httpd_resp_send_404(req);
        return ESP_OK;
    }

    /* Check file exists */
    struct stat st;
    if (stat(filepath, &st) != 0) {
        ESP_LOGW(TAG, "File not found: %s", filepath);
        /* Serve a minimal fallback if index.html doesn't exist yet */
        if (strcmp(req->uri, "/") == 0 || strcmp(req->uri, "/index.html") == 0) {
            httpd_resp_set_type(req, "text/html");
            return httpd_resp_sendstr(req,
                "<!DOCTYPE html><html><head><meta charset='utf-8'>"
                "<meta name='viewport' content='width=device-width,initial-scale=1'>"
                "<title>SenseCore</title></head><body style='font-family:sans-serif;"
                "max-width:600px;margin:40px auto;padding:0 20px'>"
                "<h1>SenseCore</h1>"
                "<p>Dashboard files not yet uploaded to SPIFFS.</p>"
                "<p>API is active: <a href='/api/status'>/api/status</a></p>"
                "</body></html>");
        }
        httpd_resp_send_404(req);
        return ESP_OK;
    }

    /* Stream file */
    FILE *f = fopen(filepath, "r");
    if (!f) {
        httpd_resp_send_500(req);
        return ESP_OK;
    }

    httpd_resp_set_type(req, content_type);
    httpd_resp_set_hdr(req, "Cache-Control", "max-age=3600");

    char chunk[1024];
    size_t read_bytes;
    while ((read_bytes = fread(chunk, 1, sizeof(chunk), f)) > 0) {
        httpd_resp_send_chunk(req, chunk, read_bytes);
    }
    fclose(f);

    httpd_resp_send_chunk(req, NULL, 0);  /* End chunked response */
    return ESP_OK;
}

/* ---------------------------------------------------------------------------
 * CORS preflight handler
 * --------------------------------------------------------------------------- */
static esp_err_t handle_options(httpd_req_t *req)
{
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Content-Type");
    httpd_resp_set_status(req, "204 No Content");
    httpd_resp_send(req, NULL, 0);
    return ESP_OK;
}

/* ---------------------------------------------------------------------------
 * Server init
 * --------------------------------------------------------------------------- */

esp_err_t web_server_init(void)
{
    if (s_server != NULL) {
        ESP_LOGW(TAG, "Server already running");
        return ESP_OK;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 20;
    config.stack_size = 8192;
    config.lru_purge_enable = true;
    config.uri_match_fn = httpd_uri_match_wildcard;

    esp_err_t ret = httpd_start(&s_server, &config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start HTTP server: %s", esp_err_to_name(ret));
        return ret;
    }

    /* --- REST API routes --- */
    const httpd_uri_t api_routes[] = {
        { .uri = "/api/status",        .method = HTTP_GET,  .handler = handle_get_status },
        { .uri = "/api/sensors",       .method = HTTP_GET,  .handler = handle_get_sensors },
        { .uri = "/api/mode",          .method = HTTP_GET,  .handler = handle_get_mode },
        { .uri = "/api/mode",          .method = HTTP_POST, .handler = handle_post_mode },
        { .uri = "/api/config",        .method = HTTP_GET,  .handler = handle_get_config },
        { .uri = "/api/config/wifi",   .method = HTTP_POST, .handler = handle_post_config_wifi },
        { .uri = "/api/config/mqtt",   .method = HTTP_POST, .handler = handle_post_config_mqtt },
        { .uri = "/api/config/sensor", .method = HTTP_POST, .handler = handle_post_config_sensor },
        { .uri = "/api/config/reset",  .method = HTTP_POST, .handler = handle_post_config_reset },
        /* CORS preflight for all /api/ endpoints */
        { .uri = "/api/*",             .method = HTTP_OPTIONS, .handler = handle_options },
    };

    for (int i = 0; i < sizeof(api_routes) / sizeof(api_routes[0]); i++) {
        httpd_register_uri_handler(s_server, &api_routes[i]);
    }

    /* --- Static file routes --- */
    for (int i = 0; i < STATIC_FILES_COUNT; i++) {
        httpd_uri_t uri = {
            .uri = s_static_files[i].uri,
            .method = HTTP_GET,
            .handler = handle_static_file,
        };
        httpd_register_uri_handler(s_server, &uri);
    }

    ESP_LOGI(TAG, "Web server started on port 80 (%d routes)",
             (int)(sizeof(api_routes) / sizeof(api_routes[0]) + STATIC_FILES_COUNT));
    return ESP_OK;
}

esp_err_t web_server_stop(void)
{
    if (s_server == NULL) return ESP_OK;
    esp_err_t ret = httpd_stop(s_server);
    s_server = NULL;
    ESP_LOGI(TAG, "Web server stopped");
    return ret;
}

httpd_handle_t web_server_get_handle(void)
{
    return s_server;
}
