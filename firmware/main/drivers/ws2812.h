/**
 * @file ws2812.h
 * @brief WS2812B RGB LED driver for SenseCore
 *
 * Controls a single WS2812B addressable LED via the ESP32-S3 RMT peripheral.
 * Provides color setting, breathing effects, and flash patterns for
 * gesture feedback and status indication.
 *
 * Hardware: WS2812B data pin on GPIO48
 */

#ifndef WS2812_H
#define WS2812_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * Pin Definition
 * --------------------------------------------------------------------------- */
#define WS2812_GPIO_PIN     GPIO_NUM_48
#define WS2812_NUM_LEDS     1

/* ---------------------------------------------------------------------------
 * Color presets for gesture feedback
 * --------------------------------------------------------------------------- */
#define WS2812_COLOR_OFF        0x00, 0x00, 0x00
#define WS2812_COLOR_IDLE       0x10, 0x10, 0x10   /* Dim white - idle/standby */
#define WS2812_COLOR_WAVE       0x00, 0xFF, 0x00   /* Green  - wave gesture */
#define WS2812_COLOR_CIRCLE     0x00, 0x00, 0xFF   /* Blue   - circle gesture */
#define WS2812_COLOR_PUNCH      0xFF, 0x00, 0x00   /* Red    - punch gesture */
#define WS2812_COLOR_READY      0x00, 0x40, 0xFF   /* Light blue - ready */
#define WS2812_COLOR_RECORDING  0xFF, 0x00, 0x00   /* Red    - recording */
#define WS2812_COLOR_STOPPED    0x00, 0xFF, 0x00   /* Green  - stopped */
#define WS2812_COLOR_ERROR      0xFF, 0x40, 0x00   /* Orange - error */
#define WS2812_COLOR_BLE_ADV    0x80, 0x00, 0xFF   /* Purple - BLE advertising */

/* ---------------------------------------------------------------------------
 * Effect types
 * --------------------------------------------------------------------------- */
typedef enum {
    WS2812_EFFECT_NONE,       /* Solid color, no effect */
    WS2812_EFFECT_BREATHE,    /* Gradual brightness ramp up/down */
    WS2812_EFFECT_FLASH,      /* Quick on/off blink */
    WS2812_EFFECT_PULSE,      /* Single pulse then off */
} ws2812_effect_t;

/* ---------------------------------------------------------------------------
 * Function declarations
 * --------------------------------------------------------------------------- */

/**
 * @brief Initialize the WS2812B LED driver
 *
 * Sets up the RMT peripheral for WS2812B protocol on GPIO48.
 *
 * @return ESP_OK on success
 */
esp_err_t ws2812_init(void);

/**
 * @brief Set LED to a solid color
 *
 * @param r Red component (0-255)
 * @param g Green component (0-255)
 * @param b Blue component (0-255)
 * @return ESP_OK on success
 */
esp_err_t ws2812_set_color(uint8_t r, uint8_t g, uint8_t b);

/**
 * @brief Turn off the LED
 *
 * @return ESP_OK on success
 */
esp_err_t ws2812_off(void);

/**
 * @brief Start a breathing effect (gradual brightness change)
 *
 * The effect runs in the background on a FreeRTOS task.
 * Call ws2812_stop_effect() to stop it.
 *
 * @param r Base red component
 * @param g Base green component
 * @param b Base blue component
 * @param period_ms Full cycle period in milliseconds
 * @return ESP_OK on success
 */
esp_err_t ws2812_breathe(uint8_t r, uint8_t g, uint8_t b, uint32_t period_ms);

/**
 * @brief Start a flash/blink effect
 *
 * @param r Red component
 * @param g Green component
 * @param b Blue component
 * @param on_ms  On duration in milliseconds
 * @param off_ms Off duration in milliseconds
 * @param count  Number of flashes (0 = infinite)
 * @return ESP_OK on success
 */
esp_err_t ws2812_flash(uint8_t r, uint8_t g, uint8_t b,
                       uint32_t on_ms, uint32_t off_ms, uint32_t count);

/**
 * @brief Single pulse effect (flash once then off)
 *
 * @param r Red component
 * @param g Green component
 * @param b Blue component
 * @param duration_ms Pulse duration
 * @return ESP_OK on success
 */
esp_err_t ws2812_pulse(uint8_t r, uint8_t g, uint8_t b, uint32_t duration_ms);

/**
 * @brief Stop any running effect
 *
 * Stops the effect task and turns the LED off.
 *
 * @return ESP_OK on success
 */
esp_err_t ws2812_stop_effect(void);

/**
 * @brief Set LED to a gesture color preset
 *
 * Convenience function to set color based on recognized gesture class.
 *
 * @param gesture_id  Gesture class index: 0=idle, 1=wave, 2=circle, 3=punch
 * @return ESP_OK on success
 */
esp_err_t ws2812_set_gesture_color(int gesture_id);

/**
 * @brief Set global brightness scaling factor
 *
 * @param brightness 0-255 (applied as multiplier to all color values)
 */
void ws2812_set_brightness(uint8_t brightness);

#ifdef __cplusplus
}
#endif

#endif /* WS2812_H */
