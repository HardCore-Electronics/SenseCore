/**
 * @file bme280.c
 * @brief BME280 environmental sensor driver implementation
 *
 * I2C driver for Bosch BME280 temperature/humidity/pressure sensor.
 * Implements Bosch compensation formulas from the BME280 datasheet.
 * Shares I2C bus (I2C_NUM_0) with VEML7700 and Qwiic devices.
 */

#include "bme280.h"
#include "esp_log.h"
#include "driver/i2c.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "BME280";

/* ---------------------------------------------------------------------------
 * Register addresses
 * --------------------------------------------------------------------------- */
#define BME280_REG_CHIP_ID      0xD0
#define BME280_REG_RESET        0xE0
#define BME280_REG_CTRL_HUM     0xF2
#define BME280_REG_STATUS       0xF3
#define BME280_REG_CTRL_MEAS    0xF4
#define BME280_REG_CONFIG       0xF5
#define BME280_REG_DATA_START   0xF7    /* 8 bytes: press[3] temp[3] hum[2] */

/* Calibration data registers */
#define BME280_REG_CALIB00      0x88    /* 26 bytes (0x88–0xA1) */
#define BME280_REG_CALIB26      0xE1    /* 7 bytes  (0xE1–0xE7) */

#define BME280_CHIP_ID          0x60
#define BME280_RESET_CMD        0xB6

#define I2C_PORT                I2C_NUM_0
#define I2C_FREQ_HZ             400000
#define I2C_TIMEOUT_MS          100

/* ---------------------------------------------------------------------------
 * Module state
 * --------------------------------------------------------------------------- */
static bool s_initialized = false;
static uint8_t s_addr = 0;

/* Compensation parameters (from datasheet Table 16/17) */
static struct {
    uint16_t dig_T1;
    int16_t  dig_T2, dig_T3;
    uint16_t dig_P1;
    int16_t  dig_P2, dig_P3, dig_P4, dig_P5, dig_P6, dig_P7, dig_P8, dig_P9;
    uint8_t  dig_H1, dig_H3;
    int16_t  dig_H2, dig_H4, dig_H5;
    int8_t   dig_H6;
} s_calib;

static int32_t s_t_fine;   /* Shared between temp and pressure/humidity compensation */

/* ---------------------------------------------------------------------------
 * I2C helpers
 * --------------------------------------------------------------------------- */

/**
 * @brief Install I2C driver if not already installed
 */
static esp_err_t ensure_i2c_installed(int sda_gpio, int scl_gpio)
{
    /* Try to read — if bus is already initialized by another driver, this succeeds */
    uint8_t dummy;
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (s_addr << 1) | I2C_MASTER_READ, true);
    i2c_master_read_byte(cmd, &dummy, I2C_MASTER_NACK);
    i2c_master_stop(cmd);
    esp_err_t ret = i2c_master_cmd_begin(I2C_PORT, cmd, pdMS_TO_TICKS(10));
    i2c_cmd_link_delete(cmd);

    if (ret == ESP_OK || ret == ESP_ERR_TIMEOUT) {
        /* I2C driver already installed */
        return ESP_OK;
    }

    /* Install I2C driver */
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
    if (ret == ESP_ERR_INVALID_STATE) {
        /* Already installed — that's fine */
        return ESP_OK;
    }
    return ret;
}

static esp_err_t i2c_write_reg(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = { reg, val };
    return i2c_master_write_to_device(I2C_PORT, s_addr, buf, 2,
                                      pdMS_TO_TICKS(I2C_TIMEOUT_MS));
}

static esp_err_t i2c_read_regs(uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_write_read_device(I2C_PORT, s_addr, &reg, 1,
                                        data, len,
                                        pdMS_TO_TICKS(I2C_TIMEOUT_MS));
}

/* ---------------------------------------------------------------------------
 * Calibration data readout
 * --------------------------------------------------------------------------- */
static esp_err_t read_calibration(void)
{
    uint8_t buf[26];
    esp_err_t ret;

    /* Read 0x88–0xA1 (26 bytes) */
    ret = i2c_read_regs(BME280_REG_CALIB00, buf, 26);
    if (ret != ESP_OK) return ret;

    s_calib.dig_T1 = (uint16_t)(buf[1] << 8 | buf[0]);
    s_calib.dig_T2 = (int16_t)(buf[3] << 8 | buf[2]);
    s_calib.dig_T3 = (int16_t)(buf[5] << 8 | buf[4]);
    s_calib.dig_P1 = (uint16_t)(buf[7] << 8 | buf[6]);
    s_calib.dig_P2 = (int16_t)(buf[9] << 8 | buf[8]);
    s_calib.dig_P3 = (int16_t)(buf[11] << 8 | buf[10]);
    s_calib.dig_P4 = (int16_t)(buf[13] << 8 | buf[12]);
    s_calib.dig_P5 = (int16_t)(buf[15] << 8 | buf[14]);
    s_calib.dig_P6 = (int16_t)(buf[17] << 8 | buf[16]);
    s_calib.dig_P7 = (int16_t)(buf[19] << 8 | buf[18]);
    s_calib.dig_P8 = (int16_t)(buf[21] << 8 | buf[20]);
    s_calib.dig_P9 = (int16_t)(buf[23] << 8 | buf[22]);
    s_calib.dig_H1 = buf[25];  /* 0xA1 */

    /* Read 0xE1–0xE7 (7 bytes) */
    uint8_t hbuf[7];
    ret = i2c_read_regs(BME280_REG_CALIB26, hbuf, 7);
    if (ret != ESP_OK) return ret;

    s_calib.dig_H2 = (int16_t)(hbuf[1] << 8 | hbuf[0]);
    s_calib.dig_H3 = hbuf[2];
    s_calib.dig_H4 = (int16_t)((hbuf[3] << 4) | (hbuf[4] & 0x0F));
    s_calib.dig_H5 = (int16_t)((hbuf[5] << 4) | (hbuf[4] >> 4));
    s_calib.dig_H6 = (int8_t)hbuf[6];

    return ESP_OK;
}

/* ---------------------------------------------------------------------------
 * Bosch compensation formulas (from BME280 datasheet section 4.2.3)
 * --------------------------------------------------------------------------- */

static float compensate_temperature(int32_t adc_T)
{
    int32_t var1, var2;
    var1 = ((((adc_T >> 3) - ((int32_t)s_calib.dig_T1 << 1))) *
            ((int32_t)s_calib.dig_T2)) >> 11;
    var2 = (((((adc_T >> 4) - ((int32_t)s_calib.dig_T1)) *
              ((adc_T >> 4) - ((int32_t)s_calib.dig_T1))) >> 12) *
            ((int32_t)s_calib.dig_T3)) >> 14;
    s_t_fine = var1 + var2;
    return (float)((s_t_fine * 5 + 128) >> 8) / 100.0f;
}

static float compensate_pressure(int32_t adc_P)
{
    int64_t var1, var2, p;
    var1 = ((int64_t)s_t_fine) - 128000;
    var2 = var1 * var1 * (int64_t)s_calib.dig_P6;
    var2 = var2 + ((var1 * (int64_t)s_calib.dig_P5) << 17);
    var2 = var2 + (((int64_t)s_calib.dig_P4) << 35);
    var1 = ((var1 * var1 * (int64_t)s_calib.dig_P3) >> 8) +
           ((var1 * (int64_t)s_calib.dig_P2) << 12);
    var1 = (((((int64_t)1) << 47) + var1)) * ((int64_t)s_calib.dig_P1) >> 33;
    if (var1 == 0) return 0.0f;

    p = 1048576 - adc_P;
    p = (((p << 31) - var2) * 3125) / var1;
    var1 = (((int64_t)s_calib.dig_P9) * (p >> 13) * (p >> 13)) >> 25;
    var2 = (((int64_t)s_calib.dig_P8) * p) >> 19;
    p = ((p + var1 + var2) >> 8) + (((int64_t)s_calib.dig_P7) << 4);
    return (float)((uint32_t)p) / 256.0f / 100.0f;  /* Pa → hPa */
}

static float compensate_humidity(int32_t adc_H)
{
    int32_t v_x1_u32r;
    v_x1_u32r = (s_t_fine - ((int32_t)76800));
    v_x1_u32r = (((((adc_H << 14) - (((int32_t)s_calib.dig_H4) << 20) -
                    (((int32_t)s_calib.dig_H5) * v_x1_u32r)) +
                   ((int32_t)16384)) >> 15) *
                 (((((((v_x1_u32r * ((int32_t)s_calib.dig_H6)) >> 10) *
                      (((v_x1_u32r * ((int32_t)s_calib.dig_H3)) >> 11) +
                       ((int32_t)32768))) >> 10) +
                    ((int32_t)2097152)) *
                   ((int32_t)s_calib.dig_H2) + 8192) >> 14));
    v_x1_u32r = (v_x1_u32r - (((((v_x1_u32r >> 15) * (v_x1_u32r >> 15)) >> 7) *
                                ((int32_t)s_calib.dig_H1)) >> 4));
    v_x1_u32r = (v_x1_u32r < 0) ? 0 : v_x1_u32r;
    v_x1_u32r = (v_x1_u32r > 419430400) ? 419430400 : v_x1_u32r;
    return (float)(v_x1_u32r >> 12) / 1024.0f;
}

/* ---------------------------------------------------------------------------
 * Public API
 * --------------------------------------------------------------------------- */

esp_err_t bme280_init(int sda_gpio, int scl_gpio, uint8_t addr)
{
    if (s_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    s_addr = addr;

    esp_err_t ret = ensure_i2c_installed(sda_gpio, scl_gpio);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C bus init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Verify chip ID */
    uint8_t chip_id = 0;
    ret = i2c_read_regs(BME280_REG_CHIP_ID, &chip_id, 1);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read chip ID: %s", esp_err_to_name(ret));
        return ret;
    }
    if (chip_id != BME280_CHIP_ID) {
        ESP_LOGE(TAG, "Wrong chip ID: 0x%02X (expected 0x%02X)", chip_id, BME280_CHIP_ID);
        return ESP_ERR_NOT_FOUND;
    }

    /* Soft reset */
    ret = i2c_write_reg(BME280_REG_RESET, BME280_RESET_CMD);
    if (ret != ESP_OK) return ret;
    vTaskDelay(pdMS_TO_TICKS(10));

    /* Read calibration data */
    ret = read_calibration();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read calibration: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Configure: humidity oversampling must be written before ctrl_meas */
    ret = i2c_write_reg(BME280_REG_CTRL_HUM, 0x01);    /* Humidity x1 */
    if (ret != ESP_OK) return ret;

    /* Config: standby 1000ms, filter coeff 4 */
    ret = i2c_write_reg(BME280_REG_CONFIG, 0xA0);       /* t_sb=101(1000ms), filter=010(4) */
    if (ret != ESP_OK) return ret;

    /* ctrl_meas: temp x1, press x1, normal mode */
    ret = i2c_write_reg(BME280_REG_CTRL_MEAS, 0x27);    /* osrs_t=001, osrs_p=001, mode=11 */
    if (ret != ESP_OK) return ret;

    s_initialized = true;
    ESP_LOGI(TAG, "BME280 initialized (chip ID 0x%02X, addr 0x%02X)", chip_id, addr);
    return ESP_OK;
}

esp_err_t bme280_read(bme280_data_t *data)
{
    if (!s_initialized || data == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    /* Read all data registers in one burst: press[3] temp[3] hum[2] = 8 bytes */
    uint8_t buf[8];
    esp_err_t ret = i2c_read_regs(BME280_REG_DATA_START, buf, 8);
    if (ret != ESP_OK) return ret;

    int32_t adc_P = ((int32_t)buf[0] << 12) | ((int32_t)buf[1] << 4) | (buf[2] >> 4);
    int32_t adc_T = ((int32_t)buf[3] << 12) | ((int32_t)buf[4] << 4) | (buf[5] >> 4);
    int32_t adc_H = ((int32_t)buf[6] << 8) | buf[7];

    /* Temperature must be compensated first (sets s_t_fine for pressure/humidity) */
    data->temperature_c = compensate_temperature(adc_T);
    data->pressure_hpa  = compensate_pressure(adc_P);
    data->humidity_pct   = compensate_humidity(adc_H);

    return ESP_OK;
}

esp_err_t bme280_set_oversampling(uint8_t temp_os, uint8_t hum_os, uint8_t press_os)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    /* Map oversampling values: 0=skip, 1=x1, 2=x2, 4=x4, 8=x8, 16=x16 */
    static const uint8_t os_map[] = { 0, 1, 2, 3, 4, 5 };  /* index = log2(os)+1 */

    uint8_t t_bits = 1, p_bits = 1, h_bits = 1;
    for (int i = 0; i < 6; i++) {
        if ((1 << i) >= temp_os)  { t_bits = os_map[i]; break; }
    }
    for (int i = 0; i < 6; i++) {
        if ((1 << i) >= press_os) { p_bits = os_map[i]; break; }
    }
    for (int i = 0; i < 6; i++) {
        if ((1 << i) >= hum_os)   { h_bits = os_map[i]; break; }
    }

    /* Write humidity first (must be written before ctrl_meas per datasheet) */
    esp_err_t ret = i2c_write_reg(BME280_REG_CTRL_HUM, h_bits);
    if (ret != ESP_OK) return ret;

    /* ctrl_meas: [7:5]=osrs_t, [4:2]=osrs_p, [1:0]=mode(normal=0b11) */
    uint8_t ctrl = (t_bits << 5) | (p_bits << 2) | 0x03;
    return i2c_write_reg(BME280_REG_CTRL_MEAS, ctrl);
}
