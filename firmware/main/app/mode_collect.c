/**
 * @file mode_collect.c
 * @brief Data collection mode for Edge Impulse training data acquisition
 *
 * This mode facilitates collecting labeled IMU data for training gesture
 * recognition models in Edge Impulse Studio.
 *
 * Operation:
 *   - Press user button to start recording (LED turns red)
 *   - Press user button again to stop recording (LED turns green)
 *   - While recording, streams data in EI Data Forwarder format
 *   - Sample count is printed when recording stops
 *
 * The user connects the board via USB and runs:
 *   $ edge-impulse-data-forwarder --frequency 200
 *
 * LED indicators:
 *   - Green: stopped / ready to record
 *   - Red (solid): recording in progress
 *   - Red (flash): recording about to start (countdown)
 */

#include <stdio.h>
#include "app_modes.h"
#include "drivers/icm42688.h"
#include "drivers/ws2812.h"
#include "edge_impulse/ei_data_forwarder.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

static const char *TAG = "MODE_COLLECT";

/** User button GPIO */
#define COLLECT_BUTTON_GPIO     GPIO_NUM_5

/** Debounce time in milliseconds */
#define COLLECT_DEBOUNCE_MS     200

/** Data collection frequency in Hz */
#define COLLECT_FREQUENCY_HZ    200

/* ---------------------------------------------------------------------------
 * Module state
 * --------------------------------------------------------------------------- */
static volatile bool s_recording = false;
static volatile int64_t s_last_button_time = 0;
static QueueHandle_t s_button_queue = NULL;
static TaskHandle_t s_collect_task = NULL;
static volatile bool s_collect_should_stop = false;

/* ---------------------------------------------------------------------------
 * Button interrupt handler
 * --------------------------------------------------------------------------- */

static void IRAM_ATTR button_isr_handler(void *arg)
{
    int64_t now = esp_timer_get_time();
    int64_t elapsed = now - s_last_button_time;

    /* Simple debounce: ignore events within debounce window */
    if (elapsed > (COLLECT_DEBOUNCE_MS * 1000)) {
        s_last_button_time = now;
        uint32_t event = 1;
        BaseType_t xHigherPriorityTaskWoken = pdFALSE;
        xQueueSendFromISR(s_button_queue, &event, &xHigherPriorityTaskWoken);
        if (xHigherPriorityTaskWoken) {
            portYIELD_FROM_ISR();
        }
    }
}

/**
 * @brief Initialize user button with interrupt
 */
static esp_err_t collect_button_init(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << COLLECT_BUTTON_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE,  /* Button press = falling edge */
    };

    esp_err_t ret = gpio_config(&io_conf);
    if (ret != ESP_OK) return ret;

    ret = gpio_install_isr_service(0);
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        /* ESP_ERR_INVALID_STATE means ISR service already installed, that is OK */
        return ret;
    }

    ret = gpio_isr_handler_add(COLLECT_BUTTON_GPIO, button_isr_handler, NULL);
    return ret;
}

/* ---------------------------------------------------------------------------
 * Collection task
 * --------------------------------------------------------------------------- */

static void collect_task(void *arg)
{
    ESP_LOGI(TAG, "Data collection mode task started");
    ESP_LOGI(TAG, "Press USER button to start/stop recording");
    ESP_LOGI(TAG, "Connect with: edge-impulse-data-forwarder --frequency %d",
             COLLECT_FREQUENCY_HZ);

    printf("\n=== SenseCore Data Collection Mode ===\n");
    printf("Press button to start/stop recording\n");
    printf("Data format: ax,ay,az,gx,gy,gz (200Hz)\n\n");

    /* Show green LED to indicate ready */
    ws2812_set_color(WS2812_COLOR_STOPPED);

    uint32_t total_recordings = 0;
    uint32_t button_event;

    while (!s_collect_should_stop) {
        /* Wait for button press event (100ms timeout to check stop flag) */
        if (xQueueReceive(s_button_queue, &button_event, pdMS_TO_TICKS(100))) {
            if (!s_recording) {
                /* Start recording */
                s_recording = true;
                total_recordings++;

                /* Visual countdown: flash red 3 times */
                ESP_LOGI(TAG, "Recording starting in 3...");
                ws2812_flash(WS2812_COLOR_RECORDING, 200, 200, 3);
                vTaskDelay(pdMS_TO_TICKS(1200));

                /* Solid red = recording */
                ws2812_set_color(WS2812_COLOR_RECORDING);

                /* Start data forwarder */
                esp_err_t ret = ei_data_forwarder_start();
                if (ret != ESP_OK) {
                    ESP_LOGE(TAG, "Failed to start data forwarder");
                    s_recording = false;
                    ws2812_set_color(WS2812_COLOR_ERROR);
                    vTaskDelay(pdMS_TO_TICKS(1000));
                    ws2812_set_color(WS2812_COLOR_STOPPED);
                    continue;
                }

                printf("[REC #%lu] Recording started...\n",
                       (unsigned long)total_recordings);

            } else {
                /* Stop recording */
                s_recording = false;

                ei_data_forwarder_stop();

                uint32_t samples = ei_data_forwarder_get_sample_count();
                float duration_s = (float)samples / (float)COLLECT_FREQUENCY_HZ;

                printf("[REC #%lu] Stopped. Samples: %lu (%.1f seconds)\n",
                       (unsigned long)total_recordings,
                       (unsigned long)samples, duration_s);

                ESP_LOGI(TAG, "Recording #%lu stopped: %lu samples (%.1fs)",
                         (unsigned long)total_recordings,
                         (unsigned long)samples, duration_s);

                /* Flash green to confirm stop, then solid green */
                ws2812_flash(WS2812_COLOR_STOPPED, 100, 100, 2);
                vTaskDelay(pdMS_TO_TICKS(400));
                ws2812_set_color(WS2812_COLOR_STOPPED);
            }
        }

        /* While recording, periodically report progress */
        if (s_recording) {
            uint32_t samples = ei_data_forwarder_get_sample_count();
            if (samples > 0 && samples % (COLLECT_FREQUENCY_HZ * 5) == 0) {
                float duration_s = (float)samples / (float)COLLECT_FREQUENCY_HZ;
                printf("[REC] %lu samples (%.1fs)\n",
                       (unsigned long)samples, duration_s);
            }
        }
    }

    /* Cleanup on exit */
    ESP_LOGI(TAG, "Collect mode task exiting");
    if (s_recording) {
        ei_data_forwarder_stop();
        s_recording = false;
    }
    ws2812_off();
    s_collect_task = NULL;
    vTaskDelete(NULL);
}

/* ---------------------------------------------------------------------------
 * Public API
 * --------------------------------------------------------------------------- */

esp_err_t mode_collect_start(void)
{
    if (s_collect_task != NULL) {
        ESP_LOGW(TAG, "Collect mode already running");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Starting data collection mode");
    s_collect_should_stop = false;
    s_recording = false;

    /* Create button event queue */
    s_button_queue = xQueueCreate(8, sizeof(uint32_t));
    if (s_button_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create button queue");
        return ESP_ERR_NO_MEM;
    }

    /* Initialize button with interrupt */
    esp_err_t ret = collect_button_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Button init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Initialize data forwarder */
    ret = ei_data_forwarder_init(COLLECT_FREQUENCY_HZ);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Data forwarder init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Create collection task */
    BaseType_t xret = xTaskCreate(collect_task, "collect", 4096, NULL, 5,
                                   &s_collect_task);
    if (xret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create collect task");
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

esp_err_t mode_collect_stop(void)
{
    if (s_collect_task == NULL) return ESP_OK;

    ESP_LOGI(TAG, "Stopping collect mode");
    s_collect_should_stop = true;

    /* Wait up to 2s for task to self-delete */
    for (int i = 0; i < 40 && s_collect_task != NULL; i++) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    if (s_collect_task != NULL) {
        ESP_LOGW(TAG, "Collect task did not exit cleanly, forcing delete");
        if (s_recording) {
            ei_data_forwarder_stop();
            s_recording = false;
        }
        vTaskDelete(s_collect_task);
        s_collect_task = NULL;
    }

    /* Clean up button ISR to avoid conflicts with other modes */
    gpio_isr_handler_remove(COLLECT_BUTTON_GPIO);

    /* Clean up queue */
    if (s_button_queue != NULL) {
        vQueueDelete(s_button_queue);
        s_button_queue = NULL;
    }

    s_collect_should_stop = false;
    ws2812_off();
    return ESP_OK;
}

bool mode_collect_is_running(void)
{
    return s_collect_task != NULL;
}
