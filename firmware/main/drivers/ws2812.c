/**
 * @file ws2812.c
 * @brief WS2812B RGB LED driver implementation using ESP32-S3 RMT peripheral
 *
 * Uses the ESP-IDF led_strip component for WS2812B control via the RMT
 * peripheral. Provides solid color, breathing, flash, and pulse effects
 * running on a dedicated FreeRTOS task.
 */

#include <math.h>
#include <string.h>
#include "ws2812.h"
#include "esp_log.h"
#include "led_strip.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static const char *TAG = "WS2812";

/* ---------------------------------------------------------------------------
 * Module state
 * --------------------------------------------------------------------------- */
static led_strip_handle_t s_led_strip = NULL;
static bool s_initialized = false;
static uint8_t s_brightness = 255;
static TaskHandle_t s_effect_task_handle = NULL;
static volatile bool s_effect_running = false;

/* Effect parameters passed to the effect task */
typedef struct {
    ws2812_effect_t type;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint32_t param1;    /* period_ms for breathe, on_ms for flash, duration for pulse */
    uint32_t param2;    /* off_ms for flash */
    uint32_t param3;    /* count for flash */
} ws2812_effect_params_t;

static ws2812_effect_params_t s_effect_params;

/* ---------------------------------------------------------------------------
 * Internal helpers
 * --------------------------------------------------------------------------- */

/**
 * @brief Apply brightness scaling and set pixel color
 */
static esp_err_t ws2812_set_pixel(uint8_t r, uint8_t g, uint8_t b)
{
    if (s_led_strip == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    /* Apply brightness scaling */
    uint8_t br = (uint8_t)(((uint16_t)r * s_brightness) / 255);
    uint8_t bg = (uint8_t)(((uint16_t)g * s_brightness) / 255);
    uint8_t bb = (uint8_t)(((uint16_t)b * s_brightness) / 255);

    esp_err_t ret = led_strip_set_pixel(s_led_strip, 0, br, bg, bb);
    if (ret != ESP_OK) return ret;

    return led_strip_refresh(s_led_strip);
}

/**
 * @brief Effect task - runs breathing, flash, and pulse effects
 */
static void ws2812_effect_task(void *arg)
{
    ws2812_effect_params_t *params = (ws2812_effect_params_t *)arg;

    ESP_LOGD(TAG, "Effect task started: type=%d", params->type);

    switch (params->type) {
    case WS2812_EFFECT_BREATHE: {
        /*
         * Breathing effect: sinusoidal brightness variation.
         * Uses a sine wave to smoothly ramp brightness up and down.
         */
        uint32_t period_ms = params->param1;
        if (period_ms == 0) period_ms = 2000;

        const uint32_t step_ms = 20;  /* 50 FPS update rate */
        uint32_t elapsed = 0;

        while (s_effect_running) {
            /* Calculate brightness factor using sine wave (0.0 to 1.0) */
            float phase = (float)elapsed / (float)period_ms * 2.0f * M_PI;
            float factor = (sinf(phase) + 1.0f) / 2.0f;

            /* Apply minimum brightness floor so LED is never fully off */
            factor = 0.05f + factor * 0.95f;

            uint8_t r = (uint8_t)((float)params->r * factor);
            uint8_t g = (uint8_t)((float)params->g * factor);
            uint8_t b = (uint8_t)((float)params->b * factor);

            ws2812_set_pixel(r, g, b);

            vTaskDelay(pdMS_TO_TICKS(step_ms));
            elapsed = (elapsed + step_ms) % period_ms;
        }
        break;
    }

    case WS2812_EFFECT_FLASH: {
        uint32_t on_ms  = params->param1;
        uint32_t off_ms = params->param2;
        uint32_t count  = params->param3;

        if (on_ms == 0) on_ms = 200;
        if (off_ms == 0) off_ms = 200;

        uint32_t flashes = 0;
        while (s_effect_running && (count == 0 || flashes < count)) {
            ws2812_set_pixel(params->r, params->g, params->b);
            vTaskDelay(pdMS_TO_TICKS(on_ms));

            if (!s_effect_running) break;

            ws2812_set_pixel(0, 0, 0);
            vTaskDelay(pdMS_TO_TICKS(off_ms));

            flashes++;
        }
        break;
    }

    case WS2812_EFFECT_PULSE: {
        uint32_t duration_ms = params->param1;
        if (duration_ms == 0) duration_ms = 300;

        ws2812_set_pixel(params->r, params->g, params->b);
        vTaskDelay(pdMS_TO_TICKS(duration_ms));
        ws2812_set_pixel(0, 0, 0);
        break;
    }

    default:
        break;
    }

    /* Clean up: turn off LED when effect ends */
    if (!s_effect_running) {
        ws2812_set_pixel(0, 0, 0);
    }

    s_effect_running = false;
    s_effect_task_handle = NULL;
    vTaskDelete(NULL);
}

/**
 * @brief Start the effect task with given parameters
 */
static esp_err_t ws2812_start_effect(ws2812_effect_t type,
                                     uint8_t r, uint8_t g, uint8_t b,
                                     uint32_t p1, uint32_t p2, uint32_t p3)
{
    /* Stop any existing effect first */
    ws2812_stop_effect();

    s_effect_params.type   = type;
    s_effect_params.r      = r;
    s_effect_params.g      = g;
    s_effect_params.b      = b;
    s_effect_params.param1 = p1;
    s_effect_params.param2 = p2;
    s_effect_params.param3 = p3;

    s_effect_running = true;

    BaseType_t ret = xTaskCreate(ws2812_effect_task, "ws2812_fx", 2048,
                                 &s_effect_params, 3, &s_effect_task_handle);
    if (ret != pdPASS) {
        s_effect_running = false;
        ESP_LOGE(TAG, "Failed to create effect task");
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

/* ---------------------------------------------------------------------------
 * Public API
 * --------------------------------------------------------------------------- */

esp_err_t ws2812_init(void)
{
    if (s_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    /* Configure LED strip using the RMT backend */
    led_strip_config_t strip_config = {
        .strip_gpio_num = WS2812_GPIO_PIN,
        .max_leds = WS2812_NUM_LEDS,
        .led_pixel_format = LED_PIXEL_FORMAT_GRB,
        .led_model = LED_MODEL_WS2812,
    };

    led_strip_rmt_config_t rmt_config = {
        .resolution_hz = 10 * 1000 * 1000,   /* 10 MHz for accurate WS2812B timing */
        .flags.with_dma = false,
    };

    esp_err_t ret = led_strip_new_rmt_device(&strip_config, &rmt_config, &s_led_strip);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LED strip init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Start with LED off */
    led_strip_clear(s_led_strip);

    s_initialized = true;
    ESP_LOGI(TAG, "WS2812B initialized on GPIO%d", WS2812_GPIO_PIN);
    return ESP_OK;
}

esp_err_t ws2812_set_color(uint8_t r, uint8_t g, uint8_t b)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    /* Stop any running effect before setting a solid color */
    if (s_effect_running) {
        ws2812_stop_effect();
    }

    return ws2812_set_pixel(r, g, b);
}

esp_err_t ws2812_off(void)
{
    return ws2812_set_color(0, 0, 0);
}

esp_err_t ws2812_breathe(uint8_t r, uint8_t g, uint8_t b, uint32_t period_ms)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    return ws2812_start_effect(WS2812_EFFECT_BREATHE, r, g, b, period_ms, 0, 0);
}

esp_err_t ws2812_flash(uint8_t r, uint8_t g, uint8_t b,
                       uint32_t on_ms, uint32_t off_ms, uint32_t count)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    return ws2812_start_effect(WS2812_EFFECT_FLASH, r, g, b, on_ms, off_ms, count);
}

esp_err_t ws2812_pulse(uint8_t r, uint8_t g, uint8_t b, uint32_t duration_ms)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    return ws2812_start_effect(WS2812_EFFECT_PULSE, r, g, b, duration_ms, 0, 0);
}

esp_err_t ws2812_stop_effect(void)
{
    if (s_effect_running) {
        s_effect_running = false;

        /* Give the task time to exit cleanly */
        int timeout_ms = 500;
        while (s_effect_task_handle != NULL && timeout_ms > 0) {
            vTaskDelay(pdMS_TO_TICKS(10));
            timeout_ms -= 10;
        }

        if (s_effect_task_handle != NULL) {
            ESP_LOGW(TAG, "Effect task did not exit cleanly, deleting");
            vTaskDelete(s_effect_task_handle);
            s_effect_task_handle = NULL;
        }
    }

    /* Ensure LED is off after stopping effect */
    if (s_initialized) {
        ws2812_set_pixel(0, 0, 0);
    }

    return ESP_OK;
}

esp_err_t ws2812_set_gesture_color(int gesture_id)
{
    switch (gesture_id) {
    case 0: /* Idle */
        return ws2812_set_color(WS2812_COLOR_IDLE);
    case 1: /* Wave */
        return ws2812_set_color(WS2812_COLOR_WAVE);
    case 2: /* Circle */
        return ws2812_set_color(WS2812_COLOR_CIRCLE);
    case 3: /* Punch */
        return ws2812_set_color(WS2812_COLOR_PUNCH);
    default:
        return ws2812_set_color(WS2812_COLOR_ERROR);
    }
}

void ws2812_set_brightness(uint8_t brightness)
{
    s_brightness = brightness;
    ESP_LOGI(TAG, "Brightness set to %d", brightness);
}
