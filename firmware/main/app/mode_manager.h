/**
 * @file mode_manager.h
 * @brief Runtime mode switching for SenseCore
 *
 * Manages the lifecycle of operating modes (demo, collect, stream).
 * Provides thread-safe mode switching via a mutex-protected API.
 * Handles BLE init/deinit when entering/leaving demo mode.
 */

#ifndef MODE_MANAGER_H
#define MODE_MANAGER_H

#include "app_modes.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MODE_STATE_IDLE,
    MODE_STATE_STARTING,
    MODE_STATE_RUNNING,
    MODE_STATE_STOPPING,
} mode_state_t;

/**
 * @brief Initialize mode manager (call once at boot)
 */
esp_err_t mode_manager_init(void);

/**
 * @brief Switch to a new operating mode
 *
 * Stops current mode, cleans up, starts new mode. Thread-safe.
 * Pass APP_MODE_IDLE to stop current mode without starting a new one.
 *
 * @param new_mode Target mode
 * @return ESP_OK on success
 */
esp_err_t mode_manager_switch(app_mode_t new_mode);

/**
 * @brief Get current active mode
 */
app_mode_t mode_manager_get_current(void);

/**
 * @brief Get current mode state
 */
mode_state_t mode_manager_get_state(void);

#ifdef __cplusplus
}
#endif

#endif /* MODE_MANAGER_H */
