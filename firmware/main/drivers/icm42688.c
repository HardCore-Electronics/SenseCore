/**
 * @file icm42688.c
 * @brief ICM-42688-P 6-axis IMU SPI driver implementation
 *
 * Full SPI driver for the ICM-42688-P sensor on SenseCore. Supports
 * configurable ODR, full-scale ranges, FIFO batch reads, and self-test.
 */

#include <string.h>
#include <math.h>
#include "icm42688.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "ICM42688";

/* ---------------------------------------------------------------------------
 * Module state
 * --------------------------------------------------------------------------- */
static spi_device_handle_t s_spi_handle = NULL;
static bool s_initialized = false;
static icm42688_accel_range_t s_accel_range = ICM42688_ACCEL_RANGE_16G;
static icm42688_gyro_range_t  s_gyro_range  = ICM42688_GYRO_RANGE_2000DPS;

/* ---------------------------------------------------------------------------
 * Sensitivity lookup tables
 * --------------------------------------------------------------------------- */

/** Accelerometer sensitivity in LSB/g for each full-scale range */
static const float ACCEL_SENSITIVITY[] = {
    2048.0f,   /* 16g  */
    4096.0f,   /* 8g   */
    8192.0f,   /* 4g   */
    16384.0f,  /* 2g   */
};

/** Gyroscope sensitivity in LSB/dps for each full-scale range */
static const float GYRO_SENSITIVITY[] = {
    16.4f,     /* 2000 dps   */
    32.8f,     /* 1000 dps   */
    65.5f,     /* 500 dps    */
    131.0f,    /* 250 dps    */
    262.0f,    /* 125 dps    */
    524.3f,    /* 62.5 dps   */
    1048.6f,   /* 31.25 dps  */
    2097.2f,   /* 15.625 dps */
};

/* ---------------------------------------------------------------------------
 * Low-level SPI read/write
 * --------------------------------------------------------------------------- */

/**
 * @brief Read a single register via SPI
 *
 * ICM-42688-P SPI read: send (reg | 0x80) followed by one clock byte.
 */
esp_err_t icm42688_read_register(uint8_t reg, uint8_t *value)
{
    if (s_spi_handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    spi_transaction_t txn = {
        .flags = SPI_TRANS_USE_RXDATA | SPI_TRANS_USE_TXDATA,
        .length = 16,       /* 2 bytes total */
        .tx_data = { (uint8_t)(reg | 0x80), 0x00 },
    };

    esp_err_t ret = spi_device_polling_transmit(s_spi_handle, &txn);
    if (ret == ESP_OK) {
        *value = txn.rx_data[1];
    }
    return ret;
}

/**
 * @brief Write a single register via SPI
 *
 * ICM-42688-P SPI write: send reg address (bit7=0) followed by data byte.
 */
esp_err_t icm42688_write_register(uint8_t reg, uint8_t value)
{
    if (s_spi_handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    spi_transaction_t txn = {
        .flags = SPI_TRANS_USE_TXDATA,
        .length = 16,
        .tx_data = { (uint8_t)(reg & 0x7F), value },
    };

    return spi_device_polling_transmit(s_spi_handle, &txn);
}

/**
 * @brief Burst read multiple registers
 *
 * Reads 'len' consecutive registers starting from 'start_reg'.
 */
static esp_err_t icm42688_burst_read(uint8_t start_reg, uint8_t *buf, size_t len)
{
    if (s_spi_handle == NULL || buf == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    /* Allocate DMA-capable buffers */
    uint8_t *tx_buf = heap_caps_calloc(1, len + 1, MALLOC_CAP_DMA);
    uint8_t *rx_buf = heap_caps_calloc(1, len + 1, MALLOC_CAP_DMA);
    if (tx_buf == NULL || rx_buf == NULL) {
        free(tx_buf);
        free(rx_buf);
        return ESP_ERR_NO_MEM;
    }

    tx_buf[0] = start_reg | 0x80;  /* Read bit set */

    spi_transaction_t txn = {
        .length = (len + 1) * 8,
        .tx_buffer = tx_buf,
        .rx_buffer = rx_buf,
    };

    esp_err_t ret = spi_device_polling_transmit(s_spi_handle, &txn);
    if (ret == ESP_OK) {
        memcpy(buf, &rx_buf[1], len);
    }

    free(tx_buf);
    free(rx_buf);
    return ret;
}

/**
 * @brief Select register bank
 *
 * The ICM-42688-P has 4 register banks (0-3).
 */
static esp_err_t icm42688_set_bank(uint8_t bank)
{
    return icm42688_write_register(ICM42688_REG_REG_BANK_SEL, bank & 0x03);
}

/* ---------------------------------------------------------------------------
 * Initialization
 * --------------------------------------------------------------------------- */

/**
 * @brief Initialize SPI bus and device
 */
static esp_err_t icm42688_spi_init(void)
{
    /* SPI bus configuration */
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = ICM42688_PIN_MOSI,
        .miso_io_num = ICM42688_PIN_MISO,
        .sclk_io_num = ICM42688_PIN_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 1024,
    };

    esp_err_t ret = spi_bus_initialize(ICM42688_SPI_HOST, &bus_cfg, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SPI bus init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* SPI device configuration */
    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = ICM42688_SPI_CLOCK_HZ,
        .mode = 0,                          /* CPOL=0, CPHA=0 (SPI Mode 0) */
        .spics_io_num = ICM42688_PIN_CS,
        .queue_size = 4,
        .pre_cb = NULL,
        .post_cb = NULL,
    };

    ret = spi_bus_add_device(ICM42688_SPI_HOST, &dev_cfg, &s_spi_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SPI device add failed: %s", esp_err_to_name(ret));
        spi_bus_free(ICM42688_SPI_HOST);
        return ret;
    }

    ESP_LOGI(TAG, "SPI bus initialized at %d Hz", ICM42688_SPI_CLOCK_HZ);
    return ESP_OK;
}

/**
 * @brief Configure interrupt pins as GPIO inputs
 */
static esp_err_t icm42688_gpio_init(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << ICM42688_PIN_INT1) | (1ULL << ICM42688_PIN_INT2),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    return gpio_config(&io_conf);
}

/**
 * @brief Perform soft reset and verify device identity
 */
static esp_err_t icm42688_reset_and_verify(void)
{
    esp_err_t ret;
    uint8_t who_am_i = 0;

    /* Soft reset */
    ret = icm42688_write_register(ICM42688_REG_DEVICE_CONFIG, 0x01);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write reset command");
        return ret;
    }

    /* Wait for reset to complete (datasheet: 1ms typical) */
    vTaskDelay(pdMS_TO_TICKS(10));

    /* Verify WHO_AM_I */
    ret = icm42688_read_register(ICM42688_REG_WHO_AM_I, &who_am_i);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read WHO_AM_I register");
        return ret;
    }

    if (who_am_i != ICM42688_WHO_AM_I_VALUE) {
        ESP_LOGE(TAG, "WHO_AM_I mismatch: expected 0x%02X, got 0x%02X",
                 ICM42688_WHO_AM_I_VALUE, who_am_i);
        return ESP_ERR_NOT_FOUND;
    }

    ESP_LOGI(TAG, "ICM-42688-P detected (WHO_AM_I=0x%02X)", who_am_i);
    return ESP_OK;
}

/**
 * @brief Apply sensor configuration (ODR, ranges, power mode)
 */
static esp_err_t icm42688_apply_config(const icm42688_config_t *config)
{
    esp_err_t ret;

    /* Ensure we are in bank 0 */
    ret = icm42688_set_bank(0);
    if (ret != ESP_OK) return ret;

    /* Configure accelerometer: range and ODR */
    uint8_t accel_cfg = ((uint8_t)config->accel_range << 5) | (uint8_t)config->accel_odr;
    ret = icm42688_write_register(ICM42688_REG_ACCEL_CONFIG0, accel_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure accelerometer");
        return ret;
    }

    /* Configure gyroscope: range and ODR */
    uint8_t gyro_cfg = ((uint8_t)config->gyro_range << 5) | (uint8_t)config->gyro_odr;
    ret = icm42688_write_register(ICM42688_REG_GYRO_CONFIG0, gyro_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure gyroscope");
        return ret;
    }

    /* Store current ranges for sensitivity calculation */
    s_accel_range = config->accel_range;
    s_gyro_range  = config->gyro_range;

    /* Enable accel and gyro in low-noise mode, temperature sensor on */
    uint8_t pwr = ICM42688_PWR_GYRO_MODE_LN | ICM42688_PWR_ACCEL_MODE_LN;
    ret = icm42688_write_register(ICM42688_REG_PWR_MGMT0, pwr);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set power mode");
        return ret;
    }

    /* Wait for accel and gyro to stabilize (datasheet: 200us for gyro startup) */
    vTaskDelay(pdMS_TO_TICKS(1));

    ESP_LOGI(TAG, "Configuration applied: accel_range=%d, gyro_range=%d, odr=%d",
             config->accel_range, config->gyro_range, config->accel_odr);

    return ESP_OK;
}

esp_err_t icm42688_init(const icm42688_config_t *config)
{
    esp_err_t ret;

    if (s_initialized) {
        ESP_LOGW(TAG, "Already initialized, skipping");
        return ESP_OK;
    }

    /* Use default config if none provided */
    icm42688_config_t default_cfg = ICM42688_DEFAULT_CONFIG();
    if (config == NULL) {
        config = &default_cfg;
    }

    /* Initialize SPI bus and device */
    ret = icm42688_spi_init();
    if (ret != ESP_OK) return ret;

    /* Initialize interrupt GPIO pins */
    ret = icm42688_gpio_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "GPIO init failed");
        return ret;
    }

    /* Reset device and verify WHO_AM_I */
    ret = icm42688_reset_and_verify();
    if (ret != ESP_OK) return ret;

    /* Apply configuration */
    ret = icm42688_apply_config(config);
    if (ret != ESP_OK) return ret;

    /* Configure INT1 as data ready interrupt (push-pull, active high) */
    ret = icm42688_write_register(ICM42688_REG_INT_CONFIG, 0x02);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to configure interrupt pin, continuing");
    }

    /* Enable data ready interrupt on INT1 */
    ret = icm42688_write_register(ICM42688_REG_INT_SOURCE0, 0x08);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to enable data ready interrupt, continuing");
    }

    s_initialized = true;
    ESP_LOGI(TAG, "Initialization complete");
    return ESP_OK;
}

/* ---------------------------------------------------------------------------
 * Data reading
 * --------------------------------------------------------------------------- */

esp_err_t icm42688_read_raw(icm42688_raw_data_t *raw)
{
    if (!s_initialized || raw == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    /*
     * Burst read 14 bytes starting from TEMP_DATA1 (0x1D):
     * [0-1]  Temperature
     * [2-3]  Accel X
     * [4-5]  Accel Y
     * [6-7]  Accel Z
     * [8-9]  Gyro X
     * [10-11] Gyro Y
     * [12-13] Gyro Z
     */
    uint8_t buf[14];
    esp_err_t ret = icm42688_burst_read(ICM42688_REG_TEMP_DATA1, buf, sizeof(buf));
    if (ret != ESP_OK) {
        return ret;
    }

    raw->temp    = (int16_t)((buf[0]  << 8) | buf[1]);
    raw->accel_x = (int16_t)((buf[2]  << 8) | buf[3]);
    raw->accel_y = (int16_t)((buf[4]  << 8) | buf[5]);
    raw->accel_z = (int16_t)((buf[6]  << 8) | buf[7]);
    raw->gyro_x  = (int16_t)((buf[8]  << 8) | buf[9]);
    raw->gyro_y  = (int16_t)((buf[10] << 8) | buf[11]);
    raw->gyro_z  = (int16_t)((buf[12] << 8) | buf[13]);

    return ESP_OK;
}

esp_err_t icm42688_read_scaled(icm42688_data_t *data)
{
    if (data == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    icm42688_raw_data_t raw;
    esp_err_t ret = icm42688_read_raw(&raw);
    if (ret != ESP_OK) {
        return ret;
    }

    float accel_sens = ACCEL_SENSITIVITY[s_accel_range];
    float gyro_sens  = GYRO_SENSITIVITY[s_gyro_range];

    data->ax = (float)raw.accel_x / accel_sens;
    data->ay = (float)raw.accel_y / accel_sens;
    data->az = (float)raw.accel_z / accel_sens;
    data->gx = (float)raw.gyro_x  / gyro_sens;
    data->gy = (float)raw.gyro_y  / gyro_sens;
    data->gz = (float)raw.gyro_z  / gyro_sens;

    /* Temperature conversion: T_degC = (TEMP_DATA / 132.48) + 25 */
    data->temp = ((float)raw.temp / 132.48f) + 25.0f;

    return ESP_OK;
}

/* ---------------------------------------------------------------------------
 * Self-test
 * --------------------------------------------------------------------------- */

/**
 * @brief Collect averaged samples for self-test comparison
 */
static esp_err_t icm42688_collect_average(int num_samples, float avg[6])
{
    memset(avg, 0, sizeof(float) * 6);

    for (int i = 0; i < num_samples; i++) {
        icm42688_raw_data_t raw;
        esp_err_t ret = icm42688_read_raw(&raw);
        if (ret != ESP_OK) return ret;

        avg[0] += (float)raw.accel_x;
        avg[1] += (float)raw.accel_y;
        avg[2] += (float)raw.accel_z;
        avg[3] += (float)raw.gyro_x;
        avg[4] += (float)raw.gyro_y;
        avg[5] += (float)raw.gyro_z;

        vTaskDelay(pdMS_TO_TICKS(5));
    }

    for (int i = 0; i < 6; i++) {
        avg[i] /= (float)num_samples;
    }

    return ESP_OK;
}

esp_err_t icm42688_self_test(icm42688_self_test_result_t *result)
{
    if (!s_initialized || result == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t ret;
    const int num_samples = 200;
    float normal_avg[6], st_avg[6];

    ESP_LOGI(TAG, "Starting self-test...");

    /* Save current config and set to self-test configuration */
    /* Set accel to +/-4g, gyro to +/-250dps, ODR 1kHz for self-test */
    icm42688_config_t st_cfg = {
        .accel_range = ICM42688_ACCEL_RANGE_4G,
        .gyro_range  = ICM42688_GYRO_RANGE_250DPS,
        .accel_odr   = ICM42688_ODR_1000HZ,
        .gyro_odr    = ICM42688_ODR_1000HZ,
    };
    ret = icm42688_apply_config(&st_cfg);
    if (ret != ESP_OK) return ret;

    /* Wait for sensor to stabilize */
    vTaskDelay(pdMS_TO_TICKS(100));

    /* Collect normal data */
    ret = icm42688_collect_average(num_samples, normal_avg);
    if (ret != ESP_OK) return ret;

    /* Enable self-test for all axes */
    ret = icm42688_write_register(ICM42688_REG_SELF_TEST_CONFIG, 0x7F);
    if (ret != ESP_OK) return ret;

    /* Wait for self-test to take effect */
    vTaskDelay(pdMS_TO_TICKS(100));

    /* Collect self-test data */
    ret = icm42688_collect_average(num_samples, st_avg);
    if (ret != ESP_OK) return ret;

    /* Disable self-test */
    ret = icm42688_write_register(ICM42688_REG_SELF_TEST_CONFIG, 0x00);
    if (ret != ESP_OK) return ret;

    /* Read factory self-test values from Bank 1 (gyro) and Bank 2 (accel) */
    uint8_t st_data[3];

    /* Read gyroscope self-test data from Bank 1 */
    ret = icm42688_set_bank(1);
    if (ret != ESP_OK) return ret;

    icm42688_read_register(ICM42688_REG_XG_ST_DATA, &st_data[0]);
    icm42688_read_register(ICM42688_REG_YG_ST_DATA, &st_data[1]);
    icm42688_read_register(ICM42688_REG_ZG_ST_DATA, &st_data[2]);

    float gyro_st_otp[3];
    for (int i = 0; i < 3; i++) {
        if (st_data[i] != 0) {
            gyro_st_otp[i] = powf(1.01f, (float)st_data[i] - 1.0f) * 62.5f;
        } else {
            gyro_st_otp[i] = 0.0f;
        }
    }

    /* Read accelerometer self-test data from Bank 2 */
    ret = icm42688_set_bank(2);
    if (ret != ESP_OK) return ret;

    icm42688_read_register(ICM42688_REG_XA_ST_DATA, &st_data[0]);
    icm42688_read_register(ICM42688_REG_YA_ST_DATA, &st_data[1]);
    icm42688_read_register(ICM42688_REG_ZA_ST_DATA, &st_data[2]);

    float accel_st_otp[3];
    for (int i = 0; i < 3; i++) {
        if (st_data[i] != 0) {
            accel_st_otp[i] = powf(1.01f, (float)st_data[i] - 1.0f) * 50.0f;
        } else {
            accel_st_otp[i] = 0.0f;
        }
    }

    /* Return to bank 0 */
    ret = icm42688_set_bank(0);
    if (ret != ESP_OK) return ret;

    /* Calculate self-test response and ratios */
    float st_response[6];
    for (int i = 0; i < 6; i++) {
        st_response[i] = st_avg[i] - normal_avg[i];
    }

    /* Accel self-test pass criteria: ratio between 0.5 and 1.5 */
    result->accel_x_ratio = (accel_st_otp[0] != 0.0f) ?
                            st_response[0] / accel_st_otp[0] : 0.0f;
    result->accel_y_ratio = (accel_st_otp[1] != 0.0f) ?
                            st_response[1] / accel_st_otp[1] : 0.0f;
    result->accel_z_ratio = (accel_st_otp[2] != 0.0f) ?
                            st_response[2] / accel_st_otp[2] : 0.0f;

    /* Gyro self-test pass criteria: ratio between 0.5 and 1.5 */
    result->gyro_x_ratio = (gyro_st_otp[0] != 0.0f) ?
                           st_response[3] / gyro_st_otp[0] : 0.0f;
    result->gyro_y_ratio = (gyro_st_otp[1] != 0.0f) ?
                           st_response[4] / gyro_st_otp[1] : 0.0f;
    result->gyro_z_ratio = (gyro_st_otp[2] != 0.0f) ?
                           st_response[5] / gyro_st_otp[2] : 0.0f;

    /* Determine pass/fail */
    result->accel_pass = (fabsf(result->accel_x_ratio - 1.0f) < 0.5f) &&
                         (fabsf(result->accel_y_ratio - 1.0f) < 0.5f) &&
                         (fabsf(result->accel_z_ratio - 1.0f) < 0.5f);

    result->gyro_pass = (fabsf(result->gyro_x_ratio - 1.0f) < 0.5f) &&
                        (fabsf(result->gyro_y_ratio - 1.0f) < 0.5f) &&
                        (fabsf(result->gyro_z_ratio - 1.0f) < 0.5f);

    ESP_LOGI(TAG, "Self-test results: accel=%s, gyro=%s",
             result->accel_pass ? "PASS" : "FAIL",
             result->gyro_pass  ? "PASS" : "FAIL");
    ESP_LOGI(TAG, "  Accel ratios: X=%.2f Y=%.2f Z=%.2f",
             result->accel_x_ratio, result->accel_y_ratio, result->accel_z_ratio);
    ESP_LOGI(TAG, "  Gyro ratios:  X=%.2f Y=%.2f Z=%.2f",
             result->gyro_x_ratio, result->gyro_y_ratio, result->gyro_z_ratio);

    /* Restore default configuration */
    icm42688_config_t default_cfg = ICM42688_DEFAULT_CONFIG();
    ret = icm42688_apply_config(&default_cfg);

    return ret;
}

/* ---------------------------------------------------------------------------
 * FIFO operations
 * --------------------------------------------------------------------------- */

esp_err_t icm42688_configure_fifo(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t ret;

    /* Ensure bank 0 */
    ret = icm42688_set_bank(0);
    if (ret != ESP_OK) return ret;

    /* Reset FIFO */
    ret = icm42688_write_register(ICM42688_REG_SIGNAL_PATH_RESET, 0x02);
    if (ret != ESP_OK) return ret;

    vTaskDelay(pdMS_TO_TICKS(1));

    /* Configure FIFO: stream mode */
    ret = icm42688_write_register(ICM42688_REG_FIFO_CONFIG, 0x40);
    if (ret != ESP_OK) return ret;

    /*
     * FIFO_CONFIG1: Enable accel, gyro, and temperature data in FIFO packets.
     * Bit 0: FIFO_TEMP_EN
     * Bit 1: FIFO_GYRO_EN
     * Bit 2: FIFO_ACCEL_EN
     * Bit 3: FIFO_TMST_FSYNC_EN
     */
    ret = icm42688_write_register(ICM42688_REG_FIFO_CONFIG1, 0x07);
    if (ret != ESP_OK) return ret;

    ESP_LOGI(TAG, "FIFO configured in stream mode (accel+gyro+temp)");
    return ESP_OK;
}

esp_err_t icm42688_read_fifo(icm42688_data_t *data, uint16_t max_count,
                             uint16_t *actual_count)
{
    if (!s_initialized || data == NULL || actual_count == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t ret;
    uint8_t count_buf[2];

    /* Read FIFO count */
    ret = icm42688_burst_read(ICM42688_REG_FIFO_COUNTH, count_buf, 2);
    if (ret != ESP_OK) return ret;

    uint16_t fifo_count = ((uint16_t)count_buf[0] << 8) | count_buf[1];

    /* Each packet is 16 bytes: header(1) + accel(6) + gyro(6) + temp(2) + timestamp(1) */
    uint16_t packet_count = fifo_count / ICM42688_FIFO_PACKET_SIZE_ACCEL_GYRO;
    if (packet_count > max_count) {
        packet_count = max_count;
    }
    if (packet_count > ICM42688_FIFO_MAX_PACKETS) {
        packet_count = ICM42688_FIFO_MAX_PACKETS;
    }

    float accel_sens = ACCEL_SENSITIVITY[s_accel_range];
    float gyro_sens  = GYRO_SENSITIVITY[s_gyro_range];

    *actual_count = 0;

    for (uint16_t i = 0; i < packet_count; i++) {
        uint8_t pkt[ICM42688_FIFO_PACKET_SIZE_ACCEL_GYRO];
        ret = icm42688_burst_read(ICM42688_REG_FIFO_DATA, pkt,
                                  ICM42688_FIFO_PACKET_SIZE_ACCEL_GYRO);
        if (ret != ESP_OK) break;

        /* Parse packet: skip header byte (pkt[0]) */
        int16_t ax = (int16_t)((pkt[1]  << 8) | pkt[2]);
        int16_t ay = (int16_t)((pkt[3]  << 8) | pkt[4]);
        int16_t az = (int16_t)((pkt[5]  << 8) | pkt[6]);
        int16_t gx = (int16_t)((pkt[7]  << 8) | pkt[8]);
        int16_t gy = (int16_t)((pkt[9]  << 8) | pkt[10]);
        int16_t gz = (int16_t)((pkt[11] << 8) | pkt[12]);
        int16_t t  = (int16_t)((pkt[13] << 8) | pkt[14]);

        data[i].ax   = (float)ax / accel_sens;
        data[i].ay   = (float)ay / accel_sens;
        data[i].az   = (float)az / accel_sens;
        data[i].gx   = (float)gx / gyro_sens;
        data[i].gy   = (float)gy / gyro_sens;
        data[i].gz   = (float)gz / gyro_sens;
        data[i].temp = ((float)t / 132.48f) + 25.0f;

        (*actual_count)++;
    }

    return ESP_OK;
}

/* ---------------------------------------------------------------------------
 * Configuration helpers
 * --------------------------------------------------------------------------- */

esp_err_t icm42688_set_odr(icm42688_odr_t odr)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t ret;

    /* Read current accel config, mask out ODR bits, set new ODR */
    uint8_t accel_cfg;
    ret = icm42688_read_register(ICM42688_REG_ACCEL_CONFIG0, &accel_cfg);
    if (ret != ESP_OK) return ret;

    accel_cfg = (accel_cfg & 0xF0) | (uint8_t)odr;
    ret = icm42688_write_register(ICM42688_REG_ACCEL_CONFIG0, accel_cfg);
    if (ret != ESP_OK) return ret;

    /* Same for gyro */
    uint8_t gyro_cfg;
    ret = icm42688_read_register(ICM42688_REG_GYRO_CONFIG0, &gyro_cfg);
    if (ret != ESP_OK) return ret;

    gyro_cfg = (gyro_cfg & 0xF0) | (uint8_t)odr;
    ret = icm42688_write_register(ICM42688_REG_GYRO_CONFIG0, gyro_cfg);
    if (ret != ESP_OK) return ret;

    ESP_LOGI(TAG, "ODR set to 0x%02X", odr);
    return ESP_OK;
}

esp_err_t icm42688_set_accel_range(icm42688_accel_range_t range)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t accel_cfg;
    esp_err_t ret = icm42688_read_register(ICM42688_REG_ACCEL_CONFIG0, &accel_cfg);
    if (ret != ESP_OK) return ret;

    accel_cfg = (accel_cfg & 0x1F) | ((uint8_t)range << 5);
    ret = icm42688_write_register(ICM42688_REG_ACCEL_CONFIG0, accel_cfg);
    if (ret != ESP_OK) return ret;

    s_accel_range = range;
    ESP_LOGI(TAG, "Accel range set to %d", range);
    return ESP_OK;
}

esp_err_t icm42688_set_gyro_range(icm42688_gyro_range_t range)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t gyro_cfg;
    esp_err_t ret = icm42688_read_register(ICM42688_REG_GYRO_CONFIG0, &gyro_cfg);
    if (ret != ESP_OK) return ret;

    gyro_cfg = (gyro_cfg & 0x1F) | ((uint8_t)range << 5);
    ret = icm42688_write_register(ICM42688_REG_GYRO_CONFIG0, gyro_cfg);
    if (ret != ESP_OK) return ret;

    s_gyro_range = range;
    ESP_LOGI(TAG, "Gyro range set to %d", range);
    return ESP_OK;
}

bool icm42688_is_connected(void)
{
    uint8_t who_am_i = 0;
    esp_err_t ret = icm42688_read_register(ICM42688_REG_WHO_AM_I, &who_am_i);
    return (ret == ESP_OK) && (who_am_i == ICM42688_WHO_AM_I_VALUE);
}

float icm42688_get_accel_sensitivity(void)
{
    return ACCEL_SENSITIVITY[s_accel_range];
}

float icm42688_get_gyro_sensitivity(void)
{
    return GYRO_SENSITIVITY[s_gyro_range];
}
