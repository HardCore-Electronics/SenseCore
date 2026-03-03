/**
 * @file ble_gesture.h
 * @brief BLE HID keyboard for gesture-to-keypress mapping
 *
 * Advertises as a BLE HID keyboard device and sends keypress events
 * based on recognized gestures. Allows SenseCore to act as a wireless
 * input device for presentations, media control, etc.
 *
 * Default gesture-to-key mapping:
 *   Wave   -> Right Arrow (next slide)
 *   Circle -> Enter (confirm)
 *   Punch  -> Space (play/pause)
 *   Idle   -> (no key)
 */

#ifndef BLE_GESTURE_H
#define BLE_GESTURE_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "edge_impulse/ei_inference.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * HID key codes (USB HID Usage Table)
 * --------------------------------------------------------------------------- */
#define HID_KEY_NONE            0x00
#define HID_KEY_ENTER           0x28
#define HID_KEY_SPACE           0x2C
#define HID_KEY_RIGHT_ARROW     0x4F
#define HID_KEY_LEFT_ARROW      0x50
#define HID_KEY_DOWN_ARROW      0x51
#define HID_KEY_UP_ARROW        0x52
#define HID_KEY_ESCAPE          0x29
#define HID_KEY_TAB             0x2B
#define HID_KEY_F5              0x3E    /* Start slideshow in PowerPoint */
#define HID_KEY_PAGE_DOWN       0x4E
#define HID_KEY_PAGE_UP         0x4B

/* ---------------------------------------------------------------------------
 * Gesture-to-key mapping
 * --------------------------------------------------------------------------- */
typedef struct {
    uint8_t key_code;       /** HID key code to send */
    uint8_t modifier;       /** Modifier keys (Ctrl, Shift, Alt, etc.) */
    const char *description;
} ble_gesture_key_map_t;

/* ---------------------------------------------------------------------------
 * Function declarations
 * --------------------------------------------------------------------------- */

/**
 * @brief Initialize BLE HID keyboard
 *
 * Sets up NimBLE, configures HID service, and starts advertising.
 * The device name will appear as "SenseCore" in BLE scan results.
 *
 * @return ESP_OK on success
 */
esp_err_t ble_gesture_init(void);

/**
 * @brief Send a keypress based on detected gesture
 *
 * Maps the gesture to a HID keypress and sends it over BLE.
 * Only sends if a BLE host is connected.
 *
 * @param gesture The detected gesture class
 * @return ESP_OK on success, ESP_ERR_INVALID_STATE if not connected
 */
esp_err_t ble_gesture_send_key(gesture_class_t gesture);

/**
 * @brief Check if a BLE host is connected
 *
 * @return true if connected
 */
bool ble_gesture_is_connected(void);

/**
 * @brief Update gesture-to-key mapping
 *
 * @param gesture Gesture class to remap
 * @param key_code New HID key code
 * @param modifier Modifier keys (0 for none)
 * @return ESP_OK on success
 */
esp_err_t ble_gesture_set_key_map(gesture_class_t gesture,
                                  uint8_t key_code, uint8_t modifier);

/**
 * @brief Get current gesture-to-key mapping
 *
 * @param gesture Gesture class
 * @return Pointer to mapping struct, or NULL if invalid
 */
const ble_gesture_key_map_t *ble_gesture_get_key_map(gesture_class_t gesture);

/**
 * @brief Stop BLE advertising and disconnect
 */
void ble_gesture_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* BLE_GESTURE_H */
