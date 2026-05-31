/**
 * @file main.c
 * @brief SenseCore firmware main entry point
 *
 * SenseCore is an ESP32-S3 based multi-sensor AI development board
 * featuring a 6-axis IMU (ICM-42688-P), PDM microphone (MSM261DGT003),
 * environmental sensor (BME280), ambient light sensor (VEML7700),
 * WS2812B RGB LED, and BLE HID keyboard functionality.
 *
 * Boot behavior:
 *   - Default: Demo mode (gesture recognition with LED feedback)
 *   - Hold user button for 3 seconds at boot: Data collection mode
 *   - Hold user button for 6 seconds at boot: Raw streaming mode
 *
 * Operating modes:
 *   DEMO    - Real-time gesture inference with LED and BLE output
 *   COLLECT - Multi-sensor data collection for Edge Impulse model training
 *   STREAM  - Raw sensor data streaming for debugging/visualization
 *
 * Hardware:
 *   - ESP32-S3-WROOM-1 (N16R8: 16MB Flash, 8MB PSRAM)
 *   - ICM-42688-P IMU on SPI (MOSI=11, MISO=10, SCK=9, CS=6)
 *   - MSM261DGT003 PDM mic on I2S (CLK=GPIO38, DATA=GPIO39)
 *   - BME280 env sensor on I2C (addr 0x76, SDA=GPIO3, SCL=GPIO4)
 *   - VEML7700 light sensor on I2C (addr 0x10, SDA=GPIO3, SCL=GPIO4)
 *   - WS2812B RGB LED on GPIO48
 *   - User button on GPIO5 (active low)
 *   - Qwiic I2C on SDA=GPIO3, SCL=GPIO4
 *   - USB-C for power, programming, and serial
 */

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_log.h"
#include "esp_err.h"
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "driver/gpio.h"
#include "driver/i2c.h"
#include "esp_timer.h"

#include "drivers/icm42688.h"
#include "drivers/ws2812.h"
#include "drivers/bme280.h"
#include "drivers/veml7700.h"
#include "drivers/pdm_mic.h"
#include "app/app_modes.h"
#include "app/config_manager.h"
#include "app/mode_manager.h"
#include "ble/ble_gesture.h"
#include "net/spiffs_init.h"
#include "net/wifi_prov.h"
#include "net/mdns_service.h"
#include "net/web_server.h"
#include "net/ws_publisher.h"

static const char *TAG = "SENSECORE";

/* ---------------------------------------------------------------------------
 * Pin Definitions
 * --------------------------------------------------------------------------- */
#define USER_BUTTON_GPIO    GPIO_NUM_5
#define QWIIC_SDA_GPIO      GPIO_NUM_3
#define QWIIC_SCL_GPIO      GPIO_NUM_4
#define PDM_CLK_GPIO        GPIO_NUM_38
#define PDM_DATA_GPIO       GPIO_NUM_39
#define UART_TX_GPIO        GPIO_NUM_43
#define UART_RX_GPIO        GPIO_NUM_44

/* ---------------------------------------------------------------------------
 * Boot mode detection timing
 * --------------------------------------------------------------------------- */
#define MODE_SELECT_POLL_MS     50      /* Button poll interval during boot */
#define MODE_COLLECT_HOLD_MS    3000    /* Hold 3s for collect mode */
#define MODE_STREAM_HOLD_MS     6000    /* Hold 6s for stream mode */
#define MODE_SELECT_TIMEOUT_MS  7000    /* Max wait time for mode selection */

/* ---------------------------------------------------------------------------
 * Mode name strings
 * --------------------------------------------------------------------------- */
const char *app_mode_names[] = {
    [APP_MODE_DEMO]    = "DEMO",
    [APP_MODE_COLLECT] = "COLLECT",
    [APP_MODE_STREAM]  = "STREAM",
};

/* ---------------------------------------------------------------------------
 * NVS initialization
 * --------------------------------------------------------------------------- */

/**
 * @brief Initialize Non-Volatile Storage
 *
 * Required by WiFi and BLE subsystems. Handles NVS partition format
 * if needed (e.g., after flash erase or partition table change).
 */
static esp_err_t init_nvs(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition issue, erasing and reinitializing");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_LOGI(TAG, "NVS initialized");
    return ESP_OK;
}

/* ---------------------------------------------------------------------------
 * Network services initialization (WiFi, SPIFFS, mDNS)
 * --------------------------------------------------------------------------- */

/**
 * @brief Initialize network services for web dashboard
 *
 * Loads config from NVS, mounts SPIFFS, starts WiFi (AP or STA),
 * and registers mDNS hostname.
 */
static esp_err_t init_network_services(void)
{
    esp_err_t ret;

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    /* Load configuration from NVS */
    ret = config_manager_init();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Config manager init failed (non-fatal): %s",
                 esp_err_to_name(ret));
    }

    /* Mount SPIFFS for web dashboard assets */
    ret = spiffs_init();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "SPIFFS init failed (non-fatal): %s",
                 esp_err_to_name(ret));
    }

    /* WiFi provisioning: AP on first boot, STA after config */
    ret = wifi_prov_init();
    if (ret == ESP_OK) {
        char ip[16];
        wifi_prov_get_ip(ip, sizeof(ip));
        ESP_LOGI(TAG, "WiFi ready, IP: %s", ip);
    } else {
        ESP_LOGW(TAG, "WiFi provisioning: %s (AP mode may be active)",
                 esp_err_to_name(ret));
    }

    /* mDNS: http://sensecore.local */
    ret = mdns_service_init();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "mDNS init failed (non-fatal): %s",
                 esp_err_to_name(ret));
    }

    return ESP_OK;
}

/* ---------------------------------------------------------------------------
 * User button initialization and reading
 * --------------------------------------------------------------------------- */

/**
 * @brief Initialize user button GPIO
 */
static esp_err_t init_user_button(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << USER_BUTTON_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,      /* Active low button */
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    esp_err_t ret = gpio_config(&io_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "User button GPIO init failed");
        return ret;
    }

    ESP_LOGI(TAG, "User button initialized on GPIO%d", USER_BUTTON_GPIO);
    return ESP_OK;
}

/**
 * @brief Read user button state
 *
 * @return true if button is pressed (active low)
 */
static bool user_button_pressed(void)
{
    return gpio_get_level(USER_BUTTON_GPIO) == 0;
}

/* ---------------------------------------------------------------------------
 * Boot mode selection
 * --------------------------------------------------------------------------- */

/**
 * @brief Determine operating mode from button hold duration at boot
 *
 * LED feedback during mode selection:
 *   - White flash: checking button
 *   - Red pulse at 3s: collect mode armed
 *   - Blue pulse at 6s: stream mode armed
 *   - Green flash: demo mode (default)
 *
 * @return Selected operating mode
 */
static app_mode_t select_boot_mode(void)
{
    app_mode_t mode = APP_MODE_DEMO;

    if (!user_button_pressed()) {
        /* Button not held at boot - default to demo mode */
        ws2812_pulse(0x00, 0xFF, 0x00, 200);  /* Green pulse = demo */
        vTaskDelay(pdMS_TO_TICKS(300));
        return APP_MODE_DEMO;
    }

    ESP_LOGI(TAG, "User button held at boot, entering mode selection...");

    /* Button is held - track hold duration */
    uint32_t hold_ms = 0;
    bool collect_indicated = false;
    bool stream_indicated = false;

    /* White pulse to acknowledge button detected */
    ws2812_set_color(0xFF, 0xFF, 0xFF);

    while (user_button_pressed() && hold_ms < MODE_SELECT_TIMEOUT_MS) {
        vTaskDelay(pdMS_TO_TICKS(MODE_SELECT_POLL_MS));
        hold_ms += MODE_SELECT_POLL_MS;

        /* Visual feedback at mode thresholds */
        if (hold_ms >= MODE_COLLECT_HOLD_MS && !collect_indicated) {
            collect_indicated = true;
            ws2812_set_color(0xFF, 0x00, 0x00);  /* Red = collect mode ready */
            ESP_LOGI(TAG, "Collect mode armed (release button now)");
        }

        if (hold_ms >= MODE_STREAM_HOLD_MS && !stream_indicated) {
            stream_indicated = true;
            ws2812_set_color(0x00, 0x00, 0xFF);  /* Blue = stream mode ready */
            ESP_LOGI(TAG, "Stream mode armed (release button now)");
        }
    }

    /* Determine mode based on hold duration when button was released */
    if (hold_ms >= MODE_STREAM_HOLD_MS) {
        mode = APP_MODE_STREAM;
    } else if (hold_ms >= MODE_COLLECT_HOLD_MS) {
        mode = APP_MODE_COLLECT;
    } else {
        mode = APP_MODE_DEMO;
    }

    /* Confirmation flash */
    ws2812_off();
    vTaskDelay(pdMS_TO_TICKS(200));

    switch (mode) {
    case APP_MODE_DEMO:
        ws2812_flash(0x00, 0xFF, 0x00, 150, 150, 3);  /* Green flash x3 */
        break;
    case APP_MODE_COLLECT:
        ws2812_flash(0xFF, 0x00, 0x00, 150, 150, 3);  /* Red flash x3 */
        break;
    case APP_MODE_STREAM:
        ws2812_flash(0x00, 0x00, 0xFF, 150, 150, 3);  /* Blue flash x3 */
        break;
    default:
        break;  /* APP_MODE_IDLE / unreachable here; satisfies -Werror=switch */
    }

    vTaskDelay(pdMS_TO_TICKS(1000));

    return mode;
}

/* ---------------------------------------------------------------------------
 * Periodic environmental data push (every 5 seconds to WebSocket clients)
 * --------------------------------------------------------------------------- */

static void env_timer_callback(void *arg)
{
    bme280_data_t env;
    float lux = 0;

    esp_err_t env_ret = bme280_read(&env);
    esp_err_t lux_ret = veml7700_read_lux(&lux);

    if (env_ret == ESP_OK || lux_ret == ESP_OK) {
        ws_publisher_push_env(env_ret == ESP_OK ? &env : NULL, lux);
    }
}

static esp_err_t start_env_timer(void)
{
    const esp_timer_create_args_t args = {
        .callback = env_timer_callback,
        .name = "env_push",
    };
    esp_timer_handle_t handle;
    esp_err_t ret = esp_timer_create(&args, &handle);
    if (ret != ESP_OK) return ret;

    return esp_timer_start_periodic(handle, 5000000); /* 5 seconds */
}

/* ---------------------------------------------------------------------------
 * System information
 * --------------------------------------------------------------------------- */

/**
 * @brief Print system information at startup
 */
static void print_system_info(void)
{
    printf("\n");
    printf("============================================\n");
    printf("  SenseCore Multi-Sensor AI Dev Kit\n");
    printf("  ESP32-S3-WROOM-1 (N16R8)\n");
    printf("  Firmware v1.0.0\n");
    printf("============================================\n");
    printf("  CPU: ESP32-S3 @ 240MHz (dual-core)\n");
    printf("  Flash: 16MB QIO\n");
    printf("  PSRAM: 8MB OPI\n");
    printf("  IMU: ICM-42688-P (SPI)\n");
    printf("  Mic: MSM261DGT003 (PDM, GPIO38/39)\n");
    printf("  Env: BME280 (I2C, 0x76)\n");
    printf("  Light: VEML7700 (I2C, 0x10)\n");
    printf("  LED: WS2812B (GPIO48)\n");
    printf("  Button: GPIO5\n");
    printf("  I2C (Qwiic): SDA=GPIO3, SCL=GPIO4\n");
    printf("============================================\n");

    /* Print free memory */
    ESP_LOGI(TAG, "Free heap: %lu bytes", (unsigned long)esp_get_free_heap_size());
    ESP_LOGI(TAG, "Free PSRAM: %lu bytes",
             (unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    ESP_LOGI(TAG, "IDF version: %s", esp_get_idf_version());

    printf("\n");
}

/* ---------------------------------------------------------------------------
 * I2C bus scan (bring-up diagnostic)
 *
 * Probes every 7-bit address on I2C_NUM_0 and logs which ones ACK. Run after
 * the I2C sensors init (the bus driver is installed by the first I2C sensor).
 * Expected on a good board: 0x10 (VEML7700) and 0x76 (BME280). If only 0x76
 * answers, VEML7700/U8 is the hardware fault (see test/doc/Bringup_diagnosis.md).
 * --------------------------------------------------------------------------- */
static void i2c_bus_scan(void)
{
    ESP_LOGI(TAG, "I2C bus scan on SDA=%d/SCL=%d (expect 0x10 VEML7700, 0x76 BME280):",
             QWIIC_SDA_GPIO, QWIIC_SCL_GPIO);
    int found = 0;
    for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
        i2c_cmd_handle_t cmd = i2c_cmd_link_create();
        i2c_master_start(cmd);
        i2c_master_write_byte(cmd, (addr << 1) | I2C_MASTER_WRITE, true);
        i2c_master_stop(cmd);
        esp_err_t ret = i2c_master_cmd_begin(I2C_NUM_0, cmd, pdMS_TO_TICKS(20));
        i2c_cmd_link_delete(cmd);
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "  ACK at 0x%02X", addr);
            found++;
        }
    }
    ESP_LOGI(TAG, "I2C scan done: %d device(s) responded", found);
}

/* ---------------------------------------------------------------------------
 * Main entry point
 * --------------------------------------------------------------------------- */

void app_main(void)
{
    esp_err_t ret;

    print_system_info();

    /* -----------------------------------------------------------------------
     * Phase 1: Core system initialization
     * ----------------------------------------------------------------------- */
    ESP_LOGI(TAG, "=== Phase 1: Core System Init ===");

    /* Initialize NVS (required for WiFi, BLE, and config storage) */
    ret = init_nvs();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "NVS init failed, halting");
        return;
    }

    /* -----------------------------------------------------------------------
     * Phase 2: Hardware driver initialization
     * ----------------------------------------------------------------------- */
    ESP_LOGI(TAG, "=== Phase 2: Hardware Init ===");

    /* Initialize user button (needed for mode selection) */
    ret = init_user_button();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Button init failed, halting");
        return;
    }

    /* Initialize WS2812B LED (needed for status indication) */
    ret = ws2812_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LED init failed: %s", esp_err_to_name(ret));
        /* LED failure is non-fatal but logged */
    }

    /* Initialize ICM-42688-P IMU */
    icm42688_config_t imu_config = ICM42688_DEFAULT_CONFIG();
    ret = icm42688_init(&imu_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "IMU init failed: %s", esp_err_to_name(ret));
        /* Flash error pattern on LED */
        ws2812_flash(WS2812_COLOR_ERROR, 200, 200, 0);  /* Infinite orange flash */
        printf("\nERROR: IMU initialization failed!\n");
        printf("Check SPI connections and ICM-42688-P soldering.\n\n");
        /* Do not halt - some modes may still be useful for debugging */
    } else {
        ESP_LOGI(TAG, "IMU initialized: +/-16g, +/-2000dps, 200Hz");
    }

    /* Initialize BME280 environmental sensor (I2C, addr 0x76) */
    ret = bme280_init(QWIIC_SDA_GPIO, QWIIC_SCL_GPIO, BME280_I2C_ADDR_0x76);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "BME280 init failed (non-fatal): %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "BME280 initialized (temp/humid/pressure)");
    }

    /* Initialize VEML7700 ambient light sensor (I2C, addr 0x10) */
    ret = veml7700_init(QWIIC_SDA_GPIO, QWIIC_SCL_GPIO);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "VEML7700 init failed (non-fatal): %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "VEML7700 initialized (ambient light)");
    }

    /* Bring-up diagnostic: scan the I2C bus to confirm which devices ACK
     * (BME280 installs the bus driver above, so it is up by now). */
    i2c_bus_scan();

    /* Initialize PDM microphone (I2S, CLK=GPIO38, DATA=GPIO39) */
    pdm_mic_config_t mic_config = {
        .clk_gpio = PDM_CLK_GPIO,
        .data_gpio = PDM_DATA_GPIO,
        .sample_rate = 16000,
    };
    ret = pdm_mic_init(&mic_config);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "PDM mic init failed (non-fatal): %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "PDM mic initialized (16kHz)");
    }

    /* -----------------------------------------------------------------------
     * Phase 3: Network services (WiFi, SPIFFS, mDNS, Web Dashboard)
     * ----------------------------------------------------------------------- */
    ESP_LOGI(TAG, "=== Phase 3: Network Services ===");

    /* Brief cyan flash to indicate WiFi connecting */
    ws2812_flash(0x00, 0xFF, 0xFF, 100, 100, 3);

    ret = init_network_services();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Network services init incomplete (non-fatal)");
    }

    /* WiFi status LED (brief, before mode LEDs take over) */
    if (wifi_prov_get_state() == WIFI_PROV_STATE_CONNECTED) {
        ws2812_pulse(0x00, 0xFF, 0x80, 300);   /* Green pulse = connected */
    } else if (wifi_prov_get_state() == WIFI_PROV_STATE_AP_ACTIVE) {
        ws2812_pulse(0x80, 0x00, 0xFF, 300);   /* Purple pulse = AP mode */
    }
    vTaskDelay(pdMS_TO_TICKS(400));

    /* Start web dashboard server */
    ret = web_server_init();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Web server init failed (non-fatal): %s",
                 esp_err_to_name(ret));
    } else {
        /* Initialize WebSocket publisher on the running server */
        ret = ws_publisher_init(web_server_get_handle());
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "WebSocket publisher init failed (non-fatal): %s",
                     esp_err_to_name(ret));
        }

        /* Start periodic environmental data push to WS clients */
        ret = start_env_timer();
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Env timer start failed (non-fatal): %s",
                     esp_err_to_name(ret));
        }
    }

    /* -----------------------------------------------------------------------
     * Phase 4: Mode selection
     * ----------------------------------------------------------------------- */
    ESP_LOGI(TAG, "=== Phase 4: Mode Selection ===");
    ESP_LOGI(TAG, "Hold USER button at boot to select mode:");
    ESP_LOGI(TAG, "  Release immediately -> DEMO mode");
    ESP_LOGI(TAG, "  Hold 3s (red LED)   -> COLLECT mode");
    ESP_LOGI(TAG, "  Hold 6s (blue LED)  -> STREAM mode");

    app_mode_t mode = select_boot_mode();

    ESP_LOGI(TAG, "Selected mode: %s", app_mode_names[mode]);
    printf("\n>>> Mode: %s <<<\n\n", app_mode_names[mode]);

    /* -----------------------------------------------------------------------
     * Phase 5: Initialize mode manager
     * ----------------------------------------------------------------------- */
    ESP_LOGI(TAG, "=== Phase 5: Mode Manager Init ===");

    ret = mode_manager_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Mode manager init failed: %s", esp_err_to_name(ret));
    }

    /* -----------------------------------------------------------------------
     * Phase 6: Start selected mode (BLE handled by mode_manager)
     * ----------------------------------------------------------------------- */
    ESP_LOGI(TAG, "=== Phase 6: Starting %s Mode ===", app_mode_names[mode]);

    ret = mode_manager_switch(mode);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Mode start failed: %s", esp_err_to_name(ret));
    }

    ESP_LOGI(TAG, "=== Initialization Complete ===");

    /*
     * app_main returns here. All work is done in FreeRTOS tasks
     * created by the mode startup functions. The idle task and
     * FreeRTOS scheduler handle everything from this point.
     */
}
