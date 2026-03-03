/**
 * @file main.c
 * @brief SenseCore firmware main entry point
 *
 * SenseCore is an ESP32-S3 based gesture recognition development board
 * featuring a 6-axis IMU (ICM-42688-P), WS2812B RGB LED, and BLE HID
 * keyboard functionality.
 *
 * Boot behavior:
 *   - Default: Demo mode (gesture recognition with LED feedback)
 *   - Hold user button for 3 seconds at boot: Data collection mode
 *   - Hold user button for 6 seconds at boot: Raw streaming mode
 *
 * Operating modes:
 *   DEMO    - Real-time gesture inference with LED and BLE output
 *   COLLECT - Data collection for Edge Impulse model training
 *   STREAM  - Raw IMU data streaming for debugging/visualization
 *
 * Hardware:
 *   - ESP32-S3-WROOM-1 (N16R8: 16MB Flash, 8MB PSRAM)
 *   - ICM-42688-P IMU on SPI (MOSI=11, MISO=10, SCK=9, CS=6)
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
#include "esp_timer.h"

#include "drivers/icm42688.h"
#include "drivers/ws2812.h"
#include "app/app_modes.h"
#include "ble/ble_gesture.h"

static const char *TAG = "SENSECORE";

/* ---------------------------------------------------------------------------
 * Pin Definitions
 * --------------------------------------------------------------------------- */
#define USER_BUTTON_GPIO    GPIO_NUM_5
#define QWIIC_SDA_GPIO      GPIO_NUM_3
#define QWIIC_SCL_GPIO      GPIO_NUM_4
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
 * WiFi initialization (station mode, not connected)
 * --------------------------------------------------------------------------- */

/**
 * @brief Initialize WiFi subsystem in station mode
 *
 * Sets up the WiFi driver but does not connect to any network.
 * This prepares the subsystem for future OTA or cloud features.
 */
static esp_err_t init_wifi(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    /* Set WiFi to station mode but do not start */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));

    ESP_LOGI(TAG, "WiFi initialized (station mode, not connected)");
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
    }

    vTaskDelay(pdMS_TO_TICKS(1000));

    return mode;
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
    printf("  SenseCore Gesture Recognition Board\n");
    printf("  ESP32-S3-WROOM-1 (N16R8)\n");
    printf("  Firmware v1.0.0\n");
    printf("============================================\n");
    printf("  CPU: ESP32-S3 @ 240MHz (dual-core)\n");
    printf("  Flash: 16MB QIO\n");
    printf("  PSRAM: 8MB OPI\n");
    printf("  IMU: ICM-42688-P (SPI)\n");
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

    /* Initialize NVS (required for WiFi and BLE) */
    ret = init_nvs();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "NVS init failed, halting");
        return;
    }

    /* Initialize WiFi subsystem (station mode, not connected) */
    ret = init_wifi();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "WiFi init failed (non-fatal): %s", esp_err_to_name(ret));
        /* WiFi failure is non-fatal; continue without it */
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

    /* -----------------------------------------------------------------------
     * Phase 3: Mode selection
     * ----------------------------------------------------------------------- */
    ESP_LOGI(TAG, "=== Phase 3: Mode Selection ===");
    ESP_LOGI(TAG, "Hold USER button at boot to select mode:");
    ESP_LOGI(TAG, "  Release immediately -> DEMO mode");
    ESP_LOGI(TAG, "  Hold 3s (red LED)   -> COLLECT mode");
    ESP_LOGI(TAG, "  Hold 6s (blue LED)  -> STREAM mode");

    app_mode_t mode = select_boot_mode();

    ESP_LOGI(TAG, "Selected mode: %s", app_mode_names[mode]);
    printf("\n>>> Mode: %s <<<\n\n", app_mode_names[mode]);

    /* -----------------------------------------------------------------------
     * Phase 4: Initialize BLE (for Demo mode)
     * ----------------------------------------------------------------------- */
    if (mode == APP_MODE_DEMO) {
        ESP_LOGI(TAG, "=== Phase 4: BLE Init ===");

        ret = ble_gesture_init();
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "BLE init failed (non-fatal): %s", esp_err_to_name(ret));
            printf("WARNING: BLE HID not available.\n");
        } else {
            ESP_LOGI(TAG, "BLE HID keyboard ready (device: 'SenseCore')");
        }
    }

    /* -----------------------------------------------------------------------
     * Phase 5: Start selected mode
     * ----------------------------------------------------------------------- */
    ESP_LOGI(TAG, "=== Phase 5: Starting %s Mode ===", app_mode_names[mode]);

    switch (mode) {
    case APP_MODE_DEMO:
        ret = mode_demo_start();
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Demo mode start failed: %s", esp_err_to_name(ret));
        }
        break;

    case APP_MODE_COLLECT:
        ret = mode_collect_start();
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Collect mode start failed: %s", esp_err_to_name(ret));
        }
        break;

    case APP_MODE_STREAM:
        ret = mode_stream_start();
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Stream mode start failed: %s", esp_err_to_name(ret));
        }
        break;
    }

    ESP_LOGI(TAG, "=== Initialization Complete ===");

    /*
     * app_main returns here. All work is done in FreeRTOS tasks
     * created by the mode startup functions. The idle task and
     * FreeRTOS scheduler handle everything from this point.
     */
}
