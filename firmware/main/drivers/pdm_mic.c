/**
 * @file pdm_mic.c
 * @brief PDM microphone driver implementation using ESP32-S3 I2S
 *
 * Captures audio from the on-board MSM261DGT003 PDM microphone using
 * the ESP-IDF v5.x I2S PDM RX driver. L/R pin tied to GND selects
 * left channel (data valid on falling clock edge).
 */

#include "pdm_mic.h"
#include "esp_log.h"
#include "driver/i2s_pdm.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "PDM_MIC";

/* ---------------------------------------------------------------------------
 * Module state
 * --------------------------------------------------------------------------- */
static bool s_initialized = false;
static i2s_chan_handle_t s_rx_handle = NULL;

/* ---------------------------------------------------------------------------
 * Public API
 * --------------------------------------------------------------------------- */

esp_err_t pdm_mic_init(const pdm_mic_config_t *config)
{
    if (s_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t ret;

    /* Step 1: Allocate I2S channel */
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 4;
    chan_cfg.dma_frame_num = 256;

    ret = i2s_new_channel(&chan_cfg, NULL, &s_rx_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to allocate I2S channel: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Step 2: Configure PDM RX mode */
    i2s_pdm_rx_config_t pdm_cfg = {
        .clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(config->sample_rate),
        .slot_cfg = I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                     I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .clk = (gpio_num_t)config->clk_gpio,
            .din = (gpio_num_t)config->data_gpio,
            .invert_flags = {
                .clk_inv = false,
            },
        },
    };

    /* Left channel: L/R tied to GND → data on falling edge → left slot */
    pdm_cfg.slot_cfg.slot_mask = I2S_PDM_SLOT_LEFT;

    ret = i2s_channel_init_pdm_rx_mode(s_rx_handle, &pdm_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init PDM RX: %s", esp_err_to_name(ret));
        i2s_del_channel(s_rx_handle);
        s_rx_handle = NULL;
        return ret;
    }

    /* Step 3: Enable the channel */
    ret = i2s_channel_enable(s_rx_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to enable I2S channel: %s", esp_err_to_name(ret));
        i2s_del_channel(s_rx_handle);
        s_rx_handle = NULL;
        return ret;
    }

    s_initialized = true;
    ESP_LOGI(TAG, "PDM mic initialized (CLK=GPIO%d, DATA=GPIO%d, %luHz mono-left)",
             config->clk_gpio, config->data_gpio,
             (unsigned long)config->sample_rate);
    return ESP_OK;
}

int pdm_mic_read(int16_t *buffer, size_t samples, uint32_t timeout_ms)
{
    if (!s_initialized || buffer == NULL || samples == 0) {
        return -1;
    }

    size_t bytes_to_read = samples * sizeof(int16_t);
    size_t bytes_read = 0;

    esp_err_t ret = i2s_channel_read(s_rx_handle, buffer, bytes_to_read,
                                      &bytes_read,
                                      pdMS_TO_TICKS(timeout_ms));
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Read failed: %s", esp_err_to_name(ret));
        return -1;
    }

    return (int)(bytes_read / sizeof(int16_t));
}

esp_err_t pdm_mic_deinit(void)
{
    if (!s_initialized) {
        return ESP_OK;
    }

    esp_err_t ret;

    ret = i2s_channel_disable(s_rx_handle);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Channel disable failed: %s", esp_err_to_name(ret));
    }

    ret = i2s_del_channel(s_rx_handle);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Channel delete failed: %s", esp_err_to_name(ret));
    }

    s_rx_handle = NULL;
    s_initialized = false;
    ESP_LOGI(TAG, "PDM mic deinitialized");
    return ESP_OK;
}

bool pdm_mic_is_ready(void)
{
    return s_initialized;
}
