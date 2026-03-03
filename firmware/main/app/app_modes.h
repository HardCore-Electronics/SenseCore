/**
 * @file app_modes.h
 * @brief Application mode definitions and shared declarations for SenseCore
 *
 * Defines the operating modes and provides function declarations for
 * each mode's entry point. Shared between main.c and the mode modules.
 */

#ifndef APP_MODES_H
#define APP_MODES_H

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * Operating modes
 * --------------------------------------------------------------------------- */
typedef enum {
    APP_MODE_DEMO,      /** Out-of-box demo: inference + LED feedback */
    APP_MODE_COLLECT,   /** Data collection for Edge Impulse Studio */
    APP_MODE_STREAM,    /** Raw data streaming for debugging/plotting */
} app_mode_t;

/** Human-readable mode names */
extern const char *app_mode_names[];

/* ---------------------------------------------------------------------------
 * Mode entry points
 *
 * Each mode function creates its own FreeRTOS tasks and runs until
 * the system is reset or mode is changed.
 * --------------------------------------------------------------------------- */

/**
 * @brief Start demo mode
 *
 * Continuously reads IMU data, runs gesture inference, maps gestures
 * to LED colors, and outputs confidence scores to serial.
 * LED breathes blue when idle/ready.
 *
 * @return ESP_OK on success
 */
esp_err_t mode_demo_start(void);

/**
 * @brief Start data collection mode
 *
 * User button press toggles recording on/off. While recording,
 * streams data in EI Data Forwarder format and shows red LED.
 * Green LED when stopped.
 *
 * @return ESP_OK on success
 */
esp_err_t mode_collect_start(void);

/**
 * @brief Start raw streaming mode
 *
 * Streams raw IMU data continuously over USB serial for debugging
 * and serial plotter visualization. Supports ODR changes via serial
 * commands.
 *
 * @return ESP_OK on success
 */
esp_err_t mode_stream_start(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_MODES_H */
