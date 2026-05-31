/**
 * @file app_modes.h
 * @brief Application mode definitions and shared declarations for SenseCore
 *
 * Defines the operating modes and provides function declarations for
 * each mode's entry point. Shared between main.c and the mode modules.
 *
 * SenseCore v1.0 sensors: ICM-42688-P IMU, MSM261DGT003 PDM mic,
 * BME280 (temp/humid/pressure), VEML7700 (ambient light).
 */

#ifndef APP_MODES_H
#define APP_MODES_H

#include "esp_err.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * Operating modes
 * --------------------------------------------------------------------------- */
typedef enum {
    APP_MODE_IDLE    = -1,  /** No sensor mode active (web dashboard only) */
    APP_MODE_DEMO    = 0,   /** Out-of-box demo: inference + LED feedback */
    APP_MODE_COLLECT = 1,   /** Data collection for Edge Impulse Studio */
    APP_MODE_STREAM  = 2,   /** Raw data streaming for debugging/plotting */
} app_mode_t;

/** Human-readable mode names */
extern const char *app_mode_names[];

/* ---------------------------------------------------------------------------
 * Mode lifecycle
 *
 * Each mode creates FreeRTOS tasks on start() and cleans up on stop().
 * Modes can be switched at runtime via mode_manager.
 * --------------------------------------------------------------------------- */

/* --- Demo mode --- */
esp_err_t mode_demo_start(void);
esp_err_t mode_demo_stop(void);
bool mode_demo_is_running(void);

/* --- Collect mode --- */
esp_err_t mode_collect_start(void);
esp_err_t mode_collect_stop(void);
bool mode_collect_is_running(void);

/* --- Stream mode --- */
esp_err_t mode_stream_start(void);
esp_err_t mode_stream_stop(void);
bool mode_stream_is_running(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_MODES_H */
