/**
 * @file mode_demo.c
 * @brief Demo mode - out-of-box gesture recognition with LED feedback
 *
 * This is the default operating mode for SenseCore. It continuously:
 *   1. Reads 6-axis IMU data at 200Hz
 *   2. Pushes samples into the inference sliding window
 *   3. Runs gesture classification every inference window cycle
 *   4. Maps recognized gestures to LED colors
 *   5. Prints confidence scores to serial for monitoring
 *
 * LED behavior:
 *   - Breathing blue: idle / ready
 *   - Solid green: wave gesture detected
 *   - Solid blue: circle gesture detected
 *   - Solid red: punch gesture detected
 *   - Dim white: no confident gesture (idle)
 */

#include <stdio.h>
#include "app_modes.h"
#include "drivers/icm42688.h"
#include "drivers/ws2812.h"
#include "edge_impulse/ei_inference.h"
#include "net/ws_publisher.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "MODE_DEMO";

/** Minimum confidence threshold to accept a gesture (70%) */
#define DEMO_CONFIDENCE_THRESHOLD   0.70f

/** Inference runs every N samples (controls inference rate) */
#define DEMO_INFERENCE_INTERVAL     50

/** IMU sampling interval in microseconds (200Hz = 5000us) */
#define DEMO_SAMPLE_INTERVAL_US     5000

/** Duration to hold gesture LED color before returning to idle (ms) */
#define DEMO_GESTURE_HOLD_MS        1000

/* ---------------------------------------------------------------------------
 * Module state for lifecycle management
 * --------------------------------------------------------------------------- */
static TaskHandle_t s_demo_task = NULL;
static volatile bool s_demo_should_stop = false;

/* ---------------------------------------------------------------------------
 * Demo task
 * --------------------------------------------------------------------------- */

static void demo_task(void *arg)
{
    ESP_LOGI(TAG, "Demo mode task started");

    /* Start with breathing blue LED to indicate ready state */
    ws2812_breathe(0x00, 0x40, 0xFF, 2000);

    uint32_t sample_count = 0;
    int64_t last_gesture_time = 0;
    gesture_class_t current_gesture = GESTURE_IDLE;
    int64_t next_sample_time = esp_timer_get_time();

    while (!s_demo_should_stop) {
        /* Precise timing for consistent sample rate */
        int64_t now = esp_timer_get_time();
        int64_t wait_us = next_sample_time - now;
        if (wait_us > 1000) {
            vTaskDelay(pdMS_TO_TICKS(wait_us / 1000));
        }
        while (esp_timer_get_time() < next_sample_time) {
            /* Busy-wait for sub-ms precision */
        }
        next_sample_time += DEMO_SAMPLE_INTERVAL_US;

        /* Read IMU data */
        icm42688_data_t imu_data;
        esp_err_t ret = icm42688_read_scaled(&imu_data);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "IMU read failed");
            continue;
        }

        /* Push sample into inference buffer */
        ei_inference_push_sample(&imu_data);
        sample_count++;

        /* Run inference periodically when buffer is ready */
        if (sample_count % DEMO_INFERENCE_INTERVAL == 0 &&
            ei_inference_buffer_ready()) {

            ei_inference_result_t result;
            ret = ei_inference_run(&result);
            if (ret != ESP_OK) {
                ESP_LOGW(TAG, "Inference failed");
                continue;
            }

            /* Push to WebSocket clients */
            ws_publisher_push_inference(&result);
            ws_publisher_push_imu(&imu_data);

            /* Print confidence scores */
            printf("[DEMO] ");
            for (int i = 0; i < GESTURE_COUNT; i++) {
                printf("%s: %.1f%%  ", gesture_names[i],
                       result.scores[i] * 100.0f);
            }
            printf("\n");

            /* Update LED based on gesture detection */
            if (result.confidence >= DEMO_CONFIDENCE_THRESHOLD &&
                result.gesture != GESTURE_IDLE) {

                if (result.gesture != current_gesture) {
                    /* New gesture detected - stop any breathing effect */
                    ws2812_stop_effect();

                    /* Set gesture color */
                    ws2812_set_gesture_color(result.gesture);

                    ESP_LOGI(TAG, "Gesture: %s (%.1f%%)",
                             gesture_names[result.gesture],
                             result.confidence * 100.0f);
                }

                current_gesture = result.gesture;
                last_gesture_time = esp_timer_get_time();

            } else {
                /* Check if we should return to idle state */
                int64_t elapsed_ms = (esp_timer_get_time() - last_gesture_time) / 1000;

                if (current_gesture != GESTURE_IDLE &&
                    elapsed_ms > DEMO_GESTURE_HOLD_MS) {

                    current_gesture = GESTURE_IDLE;

                    /* Return to breathing blue */
                    ws2812_breathe(0x00, 0x40, 0xFF, 2000);

                    ESP_LOGD(TAG, "Returned to idle");
                }
            }
        }
    }

    /* Cleanup on exit */
    ESP_LOGI(TAG, "Demo mode task exiting");
    ws2812_stop_effect();
    ws2812_off();
    s_demo_task = NULL;
    vTaskDelete(NULL);
}

/* ---------------------------------------------------------------------------
 * Public API
 * --------------------------------------------------------------------------- */

esp_err_t mode_demo_start(void)
{
    if (s_demo_task != NULL) {
        ESP_LOGW(TAG, "Demo mode already running");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Starting demo mode");
    s_demo_should_stop = false;

    /* Initialize inference engine */
    esp_err_t ret = ei_inference_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Inference init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Create demo task */
    BaseType_t xret = xTaskCreate(demo_task, "demo", 8192, NULL, 5, &s_demo_task);
    if (xret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create demo task");
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

esp_err_t mode_demo_stop(void)
{
    if (s_demo_task == NULL) return ESP_OK;

    ESP_LOGI(TAG, "Stopping demo mode");
    s_demo_should_stop = true;

    /* Wait up to 2s for task to self-delete */
    for (int i = 0; i < 40 && s_demo_task != NULL; i++) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    if (s_demo_task != NULL) {
        ESP_LOGW(TAG, "Demo task did not exit cleanly, forcing delete");
        vTaskDelete(s_demo_task);
        s_demo_task = NULL;
    }

    s_demo_should_stop = false;
    ws2812_stop_effect();
    ws2812_off();
    return ESP_OK;
}

bool mode_demo_is_running(void)
{
    return s_demo_task != NULL;
}
