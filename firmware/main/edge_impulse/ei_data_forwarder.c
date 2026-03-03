/**
 * @file ei_data_forwarder.c
 * @brief Edge Impulse Data Forwarder protocol implementation
 *
 * Streams 6-axis IMU data over USB serial in the comma-separated format
 * expected by the Edge Impulse CLI data forwarder tool.
 *
 * Output format: "ax,ay,az,gx,gy,gz\r\n"
 * The data forwarder task reads the ICM-42688-P at the configured rate
 * and prints each sample as a single line to stdout.
 */

#include <stdio.h>
#include <string.h>
#include "ei_data_forwarder.h"
#include "drivers/icm42688.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "EI_DF";

/* ---------------------------------------------------------------------------
 * Module state
 * --------------------------------------------------------------------------- */
static TaskHandle_t s_stream_task_handle = NULL;
static volatile bool s_streaming = false;
static uint32_t s_frequency_hz = EI_DF_DEFAULT_FREQUENCY_HZ;
static volatile uint32_t s_sample_count = 0;
static bool s_initialized = false;

/* ---------------------------------------------------------------------------
 * Streaming task
 * --------------------------------------------------------------------------- */

/**
 * @brief Data forwarder streaming task
 *
 * Reads IMU data at the configured frequency and outputs formatted lines
 * to stdout (USB serial). Uses esp_timer for precise timing.
 */
static void data_forwarder_task(void *arg)
{
    ESP_LOGI(TAG, "Data forwarder streaming started at %lu Hz",
             (unsigned long)s_frequency_hz);

    uint32_t interval_us = 1000000 / s_frequency_hz;
    int64_t next_sample_time = esp_timer_get_time();
    char line_buf[EI_DF_LINE_BUFFER_SIZE];

    s_sample_count = 0;

    while (s_streaming) {
        /* Wait until next sample time */
        int64_t now = esp_timer_get_time();
        int64_t wait_us = next_sample_time - now;
        if (wait_us > 0) {
            /* Use vTaskDelay for waits longer than 1ms, busy-wait for shorter */
            if (wait_us > 1000) {
                vTaskDelay(pdMS_TO_TICKS(wait_us / 1000));
            }
            /* Busy-wait for remaining microseconds for precise timing */
            while (esp_timer_get_time() < next_sample_time) {
                /* spin */
            }
        }

        next_sample_time += interval_us;

        /* Read IMU data */
        icm42688_data_t data;
        esp_err_t ret = icm42688_read_scaled(&data);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "IMU read failed: %s", esp_err_to_name(ret));
            continue;
        }

        /*
         * Format data in EI Data Forwarder format:
         *   "ax,ay,az,gx,gy,gz\r\n"
         *
         * Use fixed-point-like formatting with sufficient precision.
         */
        int len = snprintf(line_buf, sizeof(line_buf),
                           "%.4f,%.4f,%.4f,%.2f,%.2f,%.2f\r\n",
                           data.ax, data.ay, data.az,
                           data.gx, data.gy, data.gz);

        if (len > 0 && len < (int)sizeof(line_buf)) {
            /* Write directly to stdout (USB serial) */
            fwrite(line_buf, 1, len, stdout);
            fflush(stdout);
        }

        s_sample_count++;

        /* Log progress periodically (every 1000 samples) */
        if (s_sample_count % 1000 == 0) {
            ESP_LOGI(TAG, "Streamed %lu samples", (unsigned long)s_sample_count);
        }
    }

    ESP_LOGI(TAG, "Data forwarder streaming stopped (total: %lu samples)",
             (unsigned long)s_sample_count);

    s_stream_task_handle = NULL;
    vTaskDelete(NULL);
}

/* ---------------------------------------------------------------------------
 * Public API
 * --------------------------------------------------------------------------- */

esp_err_t ei_data_forwarder_init(uint32_t frequency_hz)
{
    if (s_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    if (frequency_hz == 0 || frequency_hz > 4000) {
        ESP_LOGE(TAG, "Invalid frequency: %lu Hz (valid: 1-4000)",
                 (unsigned long)frequency_hz);
        return ESP_ERR_INVALID_ARG;
    }

    s_frequency_hz = frequency_hz;
    s_sample_count = 0;
    s_streaming = false;
    s_initialized = true;

    ESP_LOGI(TAG, "Data forwarder initialized (frequency=%lu Hz)",
             (unsigned long)s_frequency_hz);

    return ESP_OK;
}

esp_err_t ei_data_forwarder_start(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (s_streaming) {
        ESP_LOGW(TAG, "Already streaming");
        return ESP_OK;
    }

    s_streaming = true;

    BaseType_t ret = xTaskCreate(data_forwarder_task, "ei_df", 4096,
                                 NULL, 5, &s_stream_task_handle);
    if (ret != pdPASS) {
        s_streaming = false;
        ESP_LOGE(TAG, "Failed to create streaming task");
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

esp_err_t ei_data_forwarder_stop(void)
{
    if (!s_streaming) {
        return ESP_OK;
    }

    s_streaming = false;

    /* Wait for the task to exit */
    int timeout_ms = 1000;
    while (s_stream_task_handle != NULL && timeout_ms > 0) {
        vTaskDelay(pdMS_TO_TICKS(10));
        timeout_ms -= 10;
    }

    if (s_stream_task_handle != NULL) {
        ESP_LOGW(TAG, "Stream task did not exit cleanly, deleting");
        vTaskDelete(s_stream_task_handle);
        s_stream_task_handle = NULL;
    }

    ESP_LOGI(TAG, "Streaming stopped (total samples: %lu)",
             (unsigned long)s_sample_count);

    return ESP_OK;
}

bool ei_data_forwarder_is_streaming(void)
{
    return s_streaming;
}

esp_err_t ei_data_forwarder_set_frequency(uint32_t frequency_hz)
{
    if (frequency_hz == 0 || frequency_hz > 4000) {
        return ESP_ERR_INVALID_ARG;
    }

    if (s_streaming) {
        ESP_LOGW(TAG, "Cannot change frequency while streaming. Stop first.");
        return ESP_ERR_INVALID_STATE;
    }

    s_frequency_hz = frequency_hz;
    ESP_LOGI(TAG, "Frequency set to %lu Hz", (unsigned long)s_frequency_hz);
    return ESP_OK;
}

uint32_t ei_data_forwarder_get_sample_count(void)
{
    return s_sample_count;
}

void ei_data_forwarder_deinit(void)
{
    if (s_streaming) {
        ei_data_forwarder_stop();
    }
    s_initialized = false;
    s_sample_count = 0;
    ESP_LOGI(TAG, "Data forwarder deinitialized");
}
