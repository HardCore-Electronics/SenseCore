/**
 * @file veml7700.c
 * @brief VEML7700 ambient light sensor driver implementation
 *
 * I2C driver for Vishay VEML7700 high-accuracy ambient light sensor.
 * Shares I2C bus (I2C_NUM_0) with BME280 and Qwiic devices.
 * Fixed address 0x10.
 */

#include "veml7700.h"
#include "esp_log.h"
#include "driver/i2c.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "VEML7700";

/* ---------------------------------------------------------------------------
 * Command codes (register addresses)
 * --------------------------------------------------------------------------- */
#define VEML7700_CMD_ALS_CONF   0x00    /* ALS configuration */
#define VEML7700_CMD_ALS_WH     0x01    /* ALS high threshold */
#define VEML7700_CMD_ALS_WL     0x02    /* ALS low threshold */
#define VEML7700_CMD_PSM        0x03    /* Power saving mode */
#define VEML7700_CMD_ALS        0x04    /* ALS output data */
#define VEML7700_CMD_WHITE      0x05    /* White channel output */
#define VEML7700_CMD_ALS_INT    0x06    /* Interrupt status */

#define I2C_PORT                I2C_NUM_0
#define I2C_FREQ_HZ             400000
#define I2C_TIMEOUT_MS          100

/* ---------------------------------------------------------------------------
 * Module state
 * --------------------------------------------------------------------------- */
static bool s_initialized = false;
static uint16_t s_als_conf = 0;     /* Current config register value */
static float s_resolution = 0.0576f; /* Lux per count (default: ALS_IT=100ms, Gain=1) */

/* Resolution table: lux per count indexed by [gain][integration_time]
 * Gain: 0=x1, 1=x2, 2=x(1/8), 3=x(1/4)
 * IT:   0=25ms, 1=50ms, 2=100ms, 3=200ms, 4=400ms, 5=800ms
 * From VEML7700 application note */
static const float RESOLUTION_TABLE[4][6] = {
    /* Gain x1   */ { 0.2304f, 0.1152f, 0.0576f, 0.0288f, 0.0144f, 0.0072f },
    /* Gain x2   */ { 0.1152f, 0.0576f, 0.0288f, 0.0144f, 0.0072f, 0.0036f },
    /* Gain x1/8 */ { 1.8432f, 0.9216f, 0.4608f, 0.2304f, 0.1152f, 0.0576f },
    /* Gain x1/4 */ { 0.9216f, 0.4608f, 0.2304f, 0.1152f, 0.0576f, 0.0288f },
};

/* ---------------------------------------------------------------------------
 * I2C helpers
 * --------------------------------------------------------------------------- */

static esp_err_t veml_write_cmd(uint8_t cmd, uint16_t val)
{
    uint8_t buf[3] = { cmd, (uint8_t)(val & 0xFF), (uint8_t)(val >> 8) };
    return i2c_master_write_to_device(I2C_PORT, VEML7700_I2C_ADDR, buf, 3,
                                      pdMS_TO_TICKS(I2C_TIMEOUT_MS));
}

static esp_err_t veml_read_cmd(uint8_t cmd, uint16_t *val)
{
    uint8_t buf[2] = {0};
    esp_err_t ret = i2c_master_write_read_device(I2C_PORT, VEML7700_I2C_ADDR,
                                                  &cmd, 1, buf, 2,
                                                  pdMS_TO_TICKS(I2C_TIMEOUT_MS));
    if (ret == ESP_OK) {
        *val = (uint16_t)(buf[1] << 8 | buf[0]);
    }
    return ret;
}

/**
 * @brief Install the shared I2C driver only if it isn't already up.
 *
 * BME280 and VEML7700 share I2C_NUM_0. Probe the bus first (mirrors
 * bme280.c's ensure_i2c_installed): if a transaction returns OK or TIMEOUT,
 * a driver is already installed and we must NOT call i2c_param_config again -
 * reconfiguring a bus another driver owns was what made VEML7700 init fail
 * when it ran after BME280 (see test/doc/Bringup_diagnosis.md, I2C fix).
 */
static esp_err_t ensure_i2c_installed(int sda_gpio, int scl_gpio)
{
    uint8_t dummy;
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (VEML7700_I2C_ADDR << 1) | I2C_MASTER_READ, true);
    i2c_master_read_byte(cmd, &dummy, I2C_MASTER_NACK);
    i2c_master_stop(cmd);
    esp_err_t ret = i2c_master_cmd_begin(I2C_PORT, cmd, pdMS_TO_TICKS(10));
    i2c_cmd_link_delete(cmd);

    if (ret == ESP_OK || ret == ESP_ERR_TIMEOUT) {
        return ESP_OK;  /* driver already installed by the other sensor */
    }

    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = sda_gpio,
        .scl_io_num = scl_gpio,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_FREQ_HZ,
    };
    ret = i2c_param_config(I2C_PORT, &conf);
    if (ret != ESP_OK) return ret;

    ret = i2c_driver_install(I2C_PORT, I2C_MODE_MASTER, 0, 0, 0);
    if (ret == ESP_ERR_INVALID_STATE) return ESP_OK;  /* already installed */
    return ret;
}

/* ---------------------------------------------------------------------------
 * Public API
 * --------------------------------------------------------------------------- */

esp_err_t veml7700_init(int sda_gpio, int scl_gpio)
{
    if (s_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    /* Share I2C_NUM_0 with BME280: only install if no driver is up yet, and
     * never reconfigure a bus the other sensor already owns. */
    esp_err_t ret = ensure_i2c_installed(sda_gpio, scl_gpio);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C bus init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Verify device is present by reading ALS_CONF. The very first read right
     * after the bus comes up can fail even though the part is fine - the boot
     * I2C scan ACKs 0x10 ~10 ms later (see test/doc/Bringup_diagnosis.md). Retry
     * briefly before giving up. */
    uint16_t conf_val;
    ret = ESP_FAIL;
    for (int attempt = 0; attempt < 8 && ret != ESP_OK; attempt++) {
        ret = veml_read_cmd(VEML7700_CMD_ALS_CONF, &conf_val);
        if (ret != ESP_OK) vTaskDelay(pdMS_TO_TICKS(5));
    }
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Device not responding at 0x%02X: %s",
                 VEML7700_I2C_ADDR, esp_err_to_name(ret));
        return ret;
    }

    /* Configure: ALS_IT=100ms, ALS_GAIN=x1, ALS_SD=0 (power on) */
    /* ALS_CONF register bits:
     * [15:13] reserved
     * [12:11] ALS_GAIN: 00=x1, 01=x2, 10=x(1/8), 11=x(1/4)
     * [10]    reserved
     * [9:6]   ALS_IT:   1100=25ms, 1000=50ms, 0000=100ms, 0001=200ms, 0010=400ms, 0011=800ms
     * [5:4]   ALS_PERS: 00=1, 01=2, 10=4, 11=8
     * [3:2]   reserved
     * [1]     ALS_INT_EN: 0=disabled
     * [0]     ALS_SD:  0=power on, 1=shut down
     */
    s_als_conf = 0x0000;   /* IT=100ms, Gain=x1, power on */
    ret = veml_write_cmd(VEML7700_CMD_ALS_CONF, s_als_conf);
    if (ret != ESP_OK) return ret;

    s_resolution = RESOLUTION_TABLE[0][2];  /* Gain x1, IT 100ms */

    /* Wait for first measurement (integration time + margin) */
    vTaskDelay(pdMS_TO_TICKS(120));

    s_initialized = true;
    ESP_LOGI(TAG, "VEML7700 initialized (Gain=x1, IT=100ms, res=%.4f lux/count)",
             s_resolution);
    return ESP_OK;
}

esp_err_t veml7700_read_lux(float *lux)
{
    if (!s_initialized || lux == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    uint16_t raw;
    esp_err_t ret = veml_read_cmd(VEML7700_CMD_ALS, &raw);
    if (ret != ESP_OK) return ret;

    float lux_val = (float)raw * s_resolution;

    /* Auto-ranging correction for high lux values (from app note) */
    if (lux_val > 1000.0f) {
        lux_val = 6.0135e-13f * lux_val * lux_val * lux_val * lux_val
                - 9.3924e-9f * lux_val * lux_val * lux_val
                + 8.1488e-5f * lux_val * lux_val
                + 1.0023f * lux_val;
    }

    *lux = lux_val;
    return ESP_OK;
}

esp_err_t veml7700_read_raw(uint16_t *raw)
{
    if (!s_initialized || raw == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    return veml_read_cmd(VEML7700_CMD_ALS, raw);
}

esp_err_t veml7700_set_integration_time(uint16_t it_ms)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    /* Map ms to ALS_IT bits [9:6] */
    uint8_t it_bits;
    uint8_t it_index;
    switch (it_ms) {
    case 25:  it_bits = 0x0C; it_index = 0; break;
    case 50:  it_bits = 0x08; it_index = 1; break;
    case 100: it_bits = 0x00; it_index = 2; break;
    case 200: it_bits = 0x01; it_index = 3; break;
    case 400: it_bits = 0x02; it_index = 4; break;
    case 800: it_bits = 0x03; it_index = 5; break;
    default:
        ESP_LOGE(TAG, "Invalid integration time: %d ms (use 25/50/100/200/400/800)",
                 it_ms);
        return ESP_ERR_INVALID_ARG;
    }

    /* Update ALS_IT bits [9:6], preserve other bits */
    s_als_conf = (s_als_conf & ~(0x0F << 6)) | ((uint16_t)it_bits << 6);
    esp_err_t ret = veml_write_cmd(VEML7700_CMD_ALS_CONF, s_als_conf);
    if (ret != ESP_OK) return ret;

    /* Update resolution based on current gain (bits [12:11]) */
    uint8_t gain_index = (s_als_conf >> 11) & 0x03;
    s_resolution = RESOLUTION_TABLE[gain_index][it_index];

    ESP_LOGI(TAG, "Integration time set to %d ms (res=%.4f lux/count)", it_ms, s_resolution);

    /* Wait for new measurement */
    vTaskDelay(pdMS_TO_TICKS(it_ms + 20));

    return ESP_OK;
}
