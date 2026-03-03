/**
 * @file mode_stream.c
 * @brief Raw data streaming mode for debugging and visualization
 *
 * Streams raw IMU data over USB serial for use with serial plotters
 * (Arduino Serial Plotter, PuTTY, etc.) and debugging tools.
 *
 * Features:
 *   - Continuous 6-axis data output at configurable ODR
 *   - Serial command interface for runtime configuration
 *   - Tab-separated format suitable for serial plotters
 *
 * Serial commands (type and press Enter):
 *   "odr 100"   - Set output data rate to 100Hz
 *   "odr 200"   - Set output data rate to 200Hz
 *   "odr 500"   - Set output data rate to 500Hz
 *   "odr 1000"  - Set output data rate to 1000Hz
 *   "stop"      - Pause streaming
 *   "start"     - Resume streaming
 *   "status"    - Print current configuration
 *   "selftest"  - Run IMU self-test
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app_modes.h"
#include "drivers/icm42688.h"
#include "drivers/ws2812.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "MODE_STREAM";

/** Default streaming rate */
#define STREAM_DEFAULT_FREQ_HZ  200

/** Serial command buffer size */
#define CMD_BUFFER_SIZE         64

/* ---------------------------------------------------------------------------
 * Module state
 * --------------------------------------------------------------------------- */
static volatile bool s_streaming = true;
static volatile uint32_t s_frequency_hz = STREAM_DEFAULT_FREQ_HZ;
static volatile uint32_t s_sample_count = 0;

/* ---------------------------------------------------------------------------
 * Command processing
 * --------------------------------------------------------------------------- */

/**
 * @brief Process a serial command
 *
 * Parses and executes commands received via serial input.
 */
static void process_command(const char *cmd)
{
    if (strncmp(cmd, "odr ", 4) == 0) {
        uint32_t new_odr = (uint32_t)atoi(cmd + 4);

        /* Map frequency to ICM-42688-P ODR register value */
        icm42688_odr_t odr_reg;
        switch (new_odr) {
        case 25:    odr_reg = ICM42688_ODR_25HZ;    break;
        case 50:    odr_reg = ICM42688_ODR_50HZ;    break;
        case 100:   odr_reg = ICM42688_ODR_100HZ;   break;
        case 200:   odr_reg = ICM42688_ODR_200HZ;   break;
        case 500:   odr_reg = ICM42688_ODR_500HZ;   break;
        case 1000:  odr_reg = ICM42688_ODR_1000HZ;  break;
        default:
            printf("[ERR] Invalid ODR. Valid: 25, 50, 100, 200, 500, 1000\n");
            return;
        }

        /* Update both IMU ODR and streaming rate */
        esp_err_t ret = icm42688_set_odr(odr_reg);
        if (ret == ESP_OK) {
            s_frequency_hz = new_odr;
            printf("[OK] ODR set to %lu Hz\n", (unsigned long)new_odr);
        } else {
            printf("[ERR] Failed to set ODR: %s\n", esp_err_to_name(ret));
        }

    } else if (strcmp(cmd, "stop") == 0) {
        s_streaming = false;
        printf("[OK] Streaming paused\n");
        ws2812_set_color(0xFF, 0x80, 0x00);  /* Orange = paused */

    } else if (strcmp(cmd, "start") == 0) {
        s_streaming = true;
        s_sample_count = 0;
        printf("[OK] Streaming resumed\n");
        ws2812_set_color(0x00, 0xFF, 0x40);  /* Green = streaming */

    } else if (strcmp(cmd, "status") == 0) {
        printf("\n=== SenseCore Stream Status ===\n");
        printf("  Streaming: %s\n", s_streaming ? "active" : "paused");
        printf("  ODR: %lu Hz\n", (unsigned long)s_frequency_hz);
        printf("  Samples: %lu\n", (unsigned long)s_sample_count);
        printf("  IMU connected: %s\n", icm42688_is_connected() ? "yes" : "no");
        printf("  Accel range: +/-%dg\n",
               16 >> (int)s_frequency_hz);  /* Simplified; actual range display */
        printf("===============================\n\n");

    } else if (strcmp(cmd, "selftest") == 0) {
        printf("[INFO] Running IMU self-test...\n");
        s_streaming = false;
        vTaskDelay(pdMS_TO_TICKS(100));

        icm42688_self_test_result_t st_result;
        esp_err_t ret = icm42688_self_test(&st_result);
        if (ret == ESP_OK) {
            printf("[SELFTEST] Accelerometer: %s\n",
                   st_result.accel_pass ? "PASS" : "FAIL");
            printf("  X ratio: %.2f  Y ratio: %.2f  Z ratio: %.2f\n",
                   st_result.accel_x_ratio, st_result.accel_y_ratio,
                   st_result.accel_z_ratio);
            printf("[SELFTEST] Gyroscope: %s\n",
                   st_result.gyro_pass ? "PASS" : "FAIL");
            printf("  X ratio: %.2f  Y ratio: %.2f  Z ratio: %.2f\n",
                   st_result.gyro_x_ratio, st_result.gyro_y_ratio,
                   st_result.gyro_z_ratio);
        } else {
            printf("[ERR] Self-test failed: %s\n", esp_err_to_name(ret));
        }

        s_streaming = true;

    } else if (strlen(cmd) > 0) {
        printf("[ERR] Unknown command: '%s'\n", cmd);
        printf("  Commands: odr <Hz>, start, stop, status, selftest\n");
    }
}

/* ---------------------------------------------------------------------------
 * Serial command reader task
 * --------------------------------------------------------------------------- */

static void command_task(void *arg)
{
    char cmd_buf[CMD_BUFFER_SIZE];
    int cmd_pos = 0;

    while (1) {
        int c = getchar();
        if (c == EOF || c < 0) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        if (c == '\n' || c == '\r') {
            if (cmd_pos > 0) {
                cmd_buf[cmd_pos] = '\0';
                process_command(cmd_buf);
                cmd_pos = 0;
            }
        } else if (cmd_pos < CMD_BUFFER_SIZE - 1) {
            cmd_buf[cmd_pos++] = (char)c;
        }
    }
}

/* ---------------------------------------------------------------------------
 * Data streaming task
 * --------------------------------------------------------------------------- */

static void stream_task(void *arg)
{
    ESP_LOGI(TAG, "Stream mode task started at %lu Hz",
             (unsigned long)s_frequency_hz);

    /* Print header for serial plotter */
    printf("ax\tay\taz\tgx\tgy\tgz\n");

    int64_t next_sample_time = esp_timer_get_time();
    char line_buf[128];

    while (1) {
        if (!s_streaming) {
            vTaskDelay(pdMS_TO_TICKS(100));
            next_sample_time = esp_timer_get_time();
            continue;
        }

        uint32_t interval_us = 1000000 / s_frequency_hz;

        /* Precise timing */
        int64_t now = esp_timer_get_time();
        int64_t wait_us = next_sample_time - now;
        if (wait_us > 1000) {
            vTaskDelay(pdMS_TO_TICKS(wait_us / 1000));
        }
        while (esp_timer_get_time() < next_sample_time) {
            /* spin for sub-ms precision */
        }
        next_sample_time += interval_us;

        /* Read IMU data */
        icm42688_data_t data;
        esp_err_t ret = icm42688_read_scaled(&data);
        if (ret != ESP_OK) {
            continue;
        }

        /* Output tab-separated format for serial plotters */
        int len = snprintf(line_buf, sizeof(line_buf),
                           "%.4f\t%.4f\t%.4f\t%.2f\t%.2f\t%.2f\n",
                           data.ax, data.ay, data.az,
                           data.gx, data.gy, data.gz);

        if (len > 0) {
            fwrite(line_buf, 1, len, stdout);
            fflush(stdout);
        }

        s_sample_count++;
    }
}

/* ---------------------------------------------------------------------------
 * Public API
 * --------------------------------------------------------------------------- */

esp_err_t mode_stream_start(void)
{
    ESP_LOGI(TAG, "Starting raw streaming mode");

    printf("\n=== SenseCore Raw Stream Mode ===\n");
    printf("Streaming 6-axis IMU data at %lu Hz\n", (unsigned long)s_frequency_hz);
    printf("Commands: odr <Hz>, start, stop, status, selftest\n\n");

    /* Green LED = streaming active */
    ws2812_set_color(0x00, 0xFF, 0x40);

    /* Create streaming task (high priority for timing) */
    BaseType_t xret = xTaskCreate(stream_task, "stream", 4096, NULL, 6, NULL);
    if (xret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create stream task");
        return ESP_ERR_NO_MEM;
    }

    /* Create command reader task (lower priority) */
    xret = xTaskCreate(command_task, "stream_cmd", 3072, NULL, 3, NULL);
    if (xret != pdPASS) {
        ESP_LOGW(TAG, "Failed to create command task (non-fatal)");
        /* Non-fatal: streaming still works without command input */
    }

    return ESP_OK;
}
