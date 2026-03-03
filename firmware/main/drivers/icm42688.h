/**
 * @file icm42688.h
 * @brief ICM-42688-P 6-axis IMU SPI driver for SenseCore
 *
 * This driver provides full access to the ICM-42688-P high-performance
 * 6-axis MEMS motion sensor via SPI. Features include configurable ODR,
 * accelerometer/gyroscope ranges, FIFO buffering, and self-test.
 *
 * Hardware connections:
 *   MOSI  = GPIO11
 *   MISO  = GPIO10
 *   SCK   = GPIO9
 *   CS    = GPIO6
 *   INT1  = GPIO13
 *   INT2  = GPIO12
 */

#ifndef ICM42688_H
#define ICM42688_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * SPI Pin Definitions
 * --------------------------------------------------------------------------- */
#define ICM42688_SPI_HOST       SPI2_HOST
#define ICM42688_PIN_MOSI       GPIO_NUM_11
#define ICM42688_PIN_MISO       GPIO_NUM_10
#define ICM42688_PIN_SCK        GPIO_NUM_9
#define ICM42688_PIN_CS         GPIO_NUM_6
#define ICM42688_PIN_INT1       GPIO_NUM_13
#define ICM42688_PIN_INT2       GPIO_NUM_12

#define ICM42688_SPI_CLOCK_HZ   (10 * 1000 * 1000)  /* 10 MHz SPI clock */

/* ---------------------------------------------------------------------------
 * Register Bank 0 Addresses
 * --------------------------------------------------------------------------- */
#define ICM42688_REG_DEVICE_CONFIG      0x11
#define ICM42688_REG_DRIVE_CONFIG       0x13
#define ICM42688_REG_INT_CONFIG         0x14
#define ICM42688_REG_FIFO_CONFIG        0x16
#define ICM42688_REG_TEMP_DATA1         0x1D
#define ICM42688_REG_TEMP_DATA0         0x1E
#define ICM42688_REG_ACCEL_DATA_X1      0x1F
#define ICM42688_REG_ACCEL_DATA_X0      0x20
#define ICM42688_REG_ACCEL_DATA_Y1      0x21
#define ICM42688_REG_ACCEL_DATA_Y0      0x22
#define ICM42688_REG_ACCEL_DATA_Z1      0x23
#define ICM42688_REG_ACCEL_DATA_Z0      0x24
#define ICM42688_REG_GYRO_DATA_X1       0x25
#define ICM42688_REG_GYRO_DATA_X0       0x26
#define ICM42688_REG_GYRO_DATA_Y1       0x27
#define ICM42688_REG_GYRO_DATA_Y0       0x28
#define ICM42688_REG_GYRO_DATA_Z1       0x29
#define ICM42688_REG_GYRO_DATA_Z0       0x2A
#define ICM42688_REG_TMST_FSYNCH        0x2B
#define ICM42688_REG_TMST_FSYNCL        0x2C
#define ICM42688_REG_INT_STATUS         0x2D
#define ICM42688_REG_FIFO_COUNTH        0x2E
#define ICM42688_REG_FIFO_COUNTL        0x2F
#define ICM42688_REG_FIFO_DATA          0x30
#define ICM42688_REG_APEX_DATA0         0x31
#define ICM42688_REG_APEX_DATA1         0x32
#define ICM42688_REG_APEX_DATA2         0x33
#define ICM42688_REG_APEX_DATA3         0x34
#define ICM42688_REG_APEX_DATA4         0x35
#define ICM42688_REG_APEX_DATA5         0x36
#define ICM42688_REG_INT_STATUS2        0x37
#define ICM42688_REG_INT_STATUS3        0x38
#define ICM42688_REG_SIGNAL_PATH_RESET  0x4B
#define ICM42688_REG_INTF_CONFIG0       0x4C
#define ICM42688_REG_INTF_CONFIG1       0x4D
#define ICM42688_REG_PWR_MGMT0         0x4E
#define ICM42688_REG_GYRO_CONFIG0       0x4F
#define ICM42688_REG_ACCEL_CONFIG0      0x50
#define ICM42688_REG_GYRO_CONFIG1       0x51
#define ICM42688_REG_GYRO_ACCEL_CONFIG0 0x52
#define ICM42688_REG_ACCEL_CONFIG1      0x53
#define ICM42688_REG_TMST_CONFIG        0x54
#define ICM42688_REG_APEX_CONFIG0       0x56
#define ICM42688_REG_SMD_CONFIG         0x57
#define ICM42688_REG_FIFO_CONFIG1       0x5F
#define ICM42688_REG_FIFO_CONFIG2       0x60
#define ICM42688_REG_FIFO_CONFIG3       0x61
#define ICM42688_REG_FSYNC_CONFIG       0x62
#define ICM42688_REG_INT_CONFIG0        0x63
#define ICM42688_REG_INT_CONFIG1        0x64
#define ICM42688_REG_INT_SOURCE0        0x65
#define ICM42688_REG_INT_SOURCE1        0x66
#define ICM42688_REG_INT_SOURCE3        0x68
#define ICM42688_REG_INT_SOURCE4        0x69
#define ICM42688_REG_FIFO_LOST_PKT0    0x6C
#define ICM42688_REG_FIFO_LOST_PKT1    0x6D
#define ICM42688_REG_SELF_TEST_CONFIG   0x70
#define ICM42688_REG_WHO_AM_I           0x75
#define ICM42688_REG_REG_BANK_SEL       0x76

/* ---------------------------------------------------------------------------
 * Register Bank 1 Addresses
 * --------------------------------------------------------------------------- */
#define ICM42688_REG_SENSOR_CONFIG0     0x03
#define ICM42688_REG_GYRO_CONFIG_STATIC2  0x0B
#define ICM42688_REG_GYRO_CONFIG_STATIC3  0x0C
#define ICM42688_REG_GYRO_CONFIG_STATIC4  0x0D
#define ICM42688_REG_GYRO_CONFIG_STATIC5  0x0E
#define ICM42688_REG_GYRO_CONFIG_STATIC6  0x0F
#define ICM42688_REG_GYRO_CONFIG_STATIC7  0x10
#define ICM42688_REG_GYRO_CONFIG_STATIC8  0x11
#define ICM42688_REG_GYRO_CONFIG_STATIC9  0x12
#define ICM42688_REG_GYRO_CONFIG_STATIC10 0x13
#define ICM42688_REG_XG_ST_DATA         0x5F
#define ICM42688_REG_YG_ST_DATA         0x60
#define ICM42688_REG_ZG_ST_DATA         0x61
#define ICM42688_REG_TMSTVAL0           0x62
#define ICM42688_REG_TMSTVAL1           0x63
#define ICM42688_REG_TMSTVAL2           0x64
#define ICM42688_REG_INTF_CONFIG4       0x7A
#define ICM42688_REG_INTF_CONFIG5       0x7B
#define ICM42688_REG_INTF_CONFIG6       0x7C

/* ---------------------------------------------------------------------------
 * Register Bank 2 Addresses
 * --------------------------------------------------------------------------- */
#define ICM42688_REG_ACCEL_CONFIG_STATIC2 0x03
#define ICM42688_REG_ACCEL_CONFIG_STATIC3 0x04
#define ICM42688_REG_ACCEL_CONFIG_STATIC4 0x05
#define ICM42688_REG_XA_ST_DATA         0x3B
#define ICM42688_REG_YA_ST_DATA         0x3C
#define ICM42688_REG_ZA_ST_DATA         0x3D

/* ---------------------------------------------------------------------------
 * WHO_AM_I expected value
 * --------------------------------------------------------------------------- */
#define ICM42688_WHO_AM_I_VALUE         0x47

/* ---------------------------------------------------------------------------
 * PWR_MGMT0 bit definitions
 * --------------------------------------------------------------------------- */
#define ICM42688_PWR_GYRO_MODE_OFF      0x00
#define ICM42688_PWR_GYRO_MODE_STANDBY  0x04
#define ICM42688_PWR_GYRO_MODE_LN       0x0C  /* Low-noise mode */
#define ICM42688_PWR_ACCEL_MODE_OFF     0x00
#define ICM42688_PWR_ACCEL_MODE_LP      0x02  /* Low-power mode */
#define ICM42688_PWR_ACCEL_MODE_LN      0x03  /* Low-noise mode */
#define ICM42688_PWR_TEMP_DISABLE       0x20

/* ---------------------------------------------------------------------------
 * Accelerometer full-scale range
 * --------------------------------------------------------------------------- */
typedef enum {
    ICM42688_ACCEL_RANGE_16G  = 0x00,  /* +/- 16g  */
    ICM42688_ACCEL_RANGE_8G   = 0x01,  /* +/- 8g   */
    ICM42688_ACCEL_RANGE_4G   = 0x02,  /* +/- 4g   */
    ICM42688_ACCEL_RANGE_2G   = 0x03,  /* +/- 2g   */
} icm42688_accel_range_t;

/* ---------------------------------------------------------------------------
 * Gyroscope full-scale range
 * --------------------------------------------------------------------------- */
typedef enum {
    ICM42688_GYRO_RANGE_2000DPS = 0x00,  /* +/- 2000 dps */
    ICM42688_GYRO_RANGE_1000DPS = 0x01,  /* +/- 1000 dps */
    ICM42688_GYRO_RANGE_500DPS  = 0x02,  /* +/- 500 dps  */
    ICM42688_GYRO_RANGE_250DPS  = 0x03,  /* +/- 250 dps  */
    ICM42688_GYRO_RANGE_125DPS  = 0x04,  /* +/- 125 dps  */
    ICM42688_GYRO_RANGE_62DPS   = 0x05,  /* +/- 62.5 dps */
    ICM42688_GYRO_RANGE_31DPS   = 0x06,  /* +/- 31.25 dps*/
    ICM42688_GYRO_RANGE_15DPS   = 0x07,  /* +/- 15.625 dps*/
} icm42688_gyro_range_t;

/* ---------------------------------------------------------------------------
 * Output data rate (ODR)
 * --------------------------------------------------------------------------- */
typedef enum {
    ICM42688_ODR_32000HZ = 0x01,
    ICM42688_ODR_16000HZ = 0x02,
    ICM42688_ODR_8000HZ  = 0x03,
    ICM42688_ODR_4000HZ  = 0x04,
    ICM42688_ODR_2000HZ  = 0x05,
    ICM42688_ODR_1000HZ  = 0x06,
    ICM42688_ODR_200HZ   = 0x07,
    ICM42688_ODR_100HZ   = 0x08,
    ICM42688_ODR_50HZ    = 0x09,
    ICM42688_ODR_25HZ    = 0x0A,
    ICM42688_ODR_12HZ    = 0x0B,
    ICM42688_ODR_6HZ     = 0x0C,
    ICM42688_ODR_3HZ     = 0x0D,
    ICM42688_ODR_1HZ     = 0x0E,
    ICM42688_ODR_500HZ   = 0x0F,
} icm42688_odr_t;

/* ---------------------------------------------------------------------------
 * FIFO configuration
 * --------------------------------------------------------------------------- */
#define ICM42688_FIFO_PACKET_SIZE_ACCEL_GYRO  16  /* Accel + Gyro + Temp + Timestamp */
#define ICM42688_FIFO_MAX_PACKETS             64

/* ---------------------------------------------------------------------------
 * Data structures
 * --------------------------------------------------------------------------- */

/** Raw 16-bit sensor data */
typedef struct {
    int16_t accel_x;
    int16_t accel_y;
    int16_t accel_z;
    int16_t gyro_x;
    int16_t gyro_y;
    int16_t gyro_z;
    int16_t temp;
} icm42688_raw_data_t;

/** Scaled floating-point sensor data (g and dps) */
typedef struct {
    float ax;   /* Acceleration X in g */
    float ay;   /* Acceleration Y in g */
    float az;   /* Acceleration Z in g */
    float gx;   /* Angular rate X in dps */
    float gy;   /* Angular rate Y in dps */
    float gz;   /* Angular rate Z in dps */
    float temp; /* Temperature in degrees C */
} icm42688_data_t;

/** Self-test results */
typedef struct {
    bool accel_pass;
    bool gyro_pass;
    float accel_x_ratio;
    float accel_y_ratio;
    float accel_z_ratio;
    float gyro_x_ratio;
    float gyro_y_ratio;
    float gyro_z_ratio;
} icm42688_self_test_result_t;

/** Driver configuration */
typedef struct {
    icm42688_accel_range_t accel_range;
    icm42688_gyro_range_t  gyro_range;
    icm42688_odr_t         accel_odr;
    icm42688_odr_t         gyro_odr;
} icm42688_config_t;

/* ---------------------------------------------------------------------------
 * Default configuration
 * --------------------------------------------------------------------------- */
#define ICM42688_DEFAULT_CONFIG() {             \
    .accel_range = ICM42688_ACCEL_RANGE_16G,    \
    .gyro_range  = ICM42688_GYRO_RANGE_2000DPS, \
    .accel_odr   = ICM42688_ODR_200HZ,          \
    .gyro_odr    = ICM42688_ODR_200HZ,          \
}

/* ---------------------------------------------------------------------------
 * Function declarations
 * --------------------------------------------------------------------------- */

/**
 * @brief Initialize the ICM-42688-P sensor
 *
 * Sets up SPI bus, verifies WHO_AM_I, and configures sensor with defaults.
 *
 * @param config Pointer to configuration struct, or NULL for defaults
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t icm42688_init(const icm42688_config_t *config);

/**
 * @brief Read raw 16-bit sensor data
 *
 * Performs burst read of accelerometer, gyroscope, and temperature registers.
 *
 * @param raw Pointer to raw data struct to fill
 * @return ESP_OK on success
 */
esp_err_t icm42688_read_raw(icm42688_raw_data_t *raw);

/**
 * @brief Read scaled sensor data in physical units
 *
 * Reads raw data and converts to g (accel), dps (gyro), and Celsius (temp).
 *
 * @param data Pointer to data struct to fill
 * @return ESP_OK on success
 */
esp_err_t icm42688_read_scaled(icm42688_data_t *data);

/**
 * @brief Run built-in self-test
 *
 * Executes the ICM-42688-P factory self-test and reports pass/fail per axis.
 *
 * @param result Pointer to self-test result struct
 * @return ESP_OK on success (check result->accel_pass and result->gyro_pass)
 */
esp_err_t icm42688_self_test(icm42688_self_test_result_t *result);

/**
 * @brief Configure the FIFO for buffered reads
 *
 * Enables FIFO in stream mode with accel+gyro data packets.
 *
 * @return ESP_OK on success
 */
esp_err_t icm42688_configure_fifo(void);

/**
 * @brief Read available data from FIFO
 *
 * @param data     Array of data structs to fill
 * @param max_count Maximum number of samples to read
 * @param actual_count Pointer to store actual number of samples read
 * @return ESP_OK on success
 */
esp_err_t icm42688_read_fifo(icm42688_data_t *data, uint16_t max_count,
                             uint16_t *actual_count);

/**
 * @brief Set output data rate for both accel and gyro
 *
 * @param odr Desired output data rate
 * @return ESP_OK on success
 */
esp_err_t icm42688_set_odr(icm42688_odr_t odr);

/**
 * @brief Set accelerometer full-scale range
 *
 * @param range Desired range
 * @return ESP_OK on success
 */
esp_err_t icm42688_set_accel_range(icm42688_accel_range_t range);

/**
 * @brief Set gyroscope full-scale range
 *
 * @param range Desired range
 * @return ESP_OK on success
 */
esp_err_t icm42688_set_gyro_range(icm42688_gyro_range_t range);

/**
 * @brief Read a single register
 *
 * @param reg Register address
 * @param value Pointer to store value
 * @return ESP_OK on success
 */
esp_err_t icm42688_read_register(uint8_t reg, uint8_t *value);

/**
 * @brief Write a single register
 *
 * @param reg Register address
 * @param value Value to write
 * @return ESP_OK on success
 */
esp_err_t icm42688_write_register(uint8_t reg, uint8_t value);

/**
 * @brief Check if the sensor is connected and responding
 *
 * @return true if WHO_AM_I matches expected value
 */
bool icm42688_is_connected(void);

/**
 * @brief Get the current accelerometer sensitivity in LSB/g
 *
 * @return Sensitivity value
 */
float icm42688_get_accel_sensitivity(void);

/**
 * @brief Get the current gyroscope sensitivity in LSB/dps
 *
 * @return Sensitivity value
 */
float icm42688_get_gyro_sensitivity(void);

#ifdef __cplusplus
}
#endif

#endif /* ICM42688_H */
