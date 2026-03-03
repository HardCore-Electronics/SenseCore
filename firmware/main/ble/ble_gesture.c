/**
 * @file ble_gesture.c
 * @brief BLE HID keyboard implementation for gesture-to-keypress mapping
 *
 * Implements a BLE HID keyboard device using NimBLE. When a gesture is
 * recognized by the inference engine, this module sends the corresponding
 * HID keypress report to the connected host.
 *
 * BLE Services:
 *   - HID Service (0x1812): keyboard input/output reports
 *   - Battery Service (0x180F): battery level (stub: always 100%)
 *   - Device Information (0x180A): manufacturer, model, etc.
 *
 * The device advertises as "SenseCore" and supports pairing with
 * encryption for HID security requirements.
 */

#include <string.h>
#include "ble_gesture.h"
#include "esp_log.h"
#include "nvs_flash.h"

/* NimBLE headers */
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "BLE_GESTURE";

/* ---------------------------------------------------------------------------
 * BLE device configuration
 * --------------------------------------------------------------------------- */
#define BLE_DEVICE_NAME         "SenseCore"
#define BLE_APPEARANCE_HID_KBD  0x03C1  /* HID Keyboard */

/* ---------------------------------------------------------------------------
 * HID Report Descriptor for a basic keyboard
 *
 * This descriptor defines:
 *   - 8-bit modifier keys (Ctrl, Shift, Alt, GUI)
 *   - 1 reserved byte
 *   - 6 key codes (standard USB HID keyboard)
 * --------------------------------------------------------------------------- */
static const uint8_t s_hid_report_map[] = {
    0x05, 0x01,       /* Usage Page (Generic Desktop) */
    0x09, 0x06,       /* Usage (Keyboard) */
    0xA1, 0x01,       /* Collection (Application) */
    0x85, 0x01,       /*   Report ID (1) */

    /* Modifier keys (8 bits) */
    0x05, 0x07,       /*   Usage Page (Key Codes) */
    0x19, 0xE0,       /*   Usage Minimum (Left Control) */
    0x29, 0xE7,       /*   Usage Maximum (Right GUI) */
    0x15, 0x00,       /*   Logical Minimum (0) */
    0x25, 0x01,       /*   Logical Maximum (1) */
    0x75, 0x01,       /*   Report Size (1) */
    0x95, 0x08,       /*   Report Count (8) */
    0x81, 0x02,       /*   Input (Data, Variable, Absolute) */

    /* Reserved byte */
    0x95, 0x01,       /*   Report Count (1) */
    0x75, 0x08,       /*   Report Size (8) */
    0x81, 0x01,       /*   Input (Constant) */

    /* LEDs (5 bits for Num/Caps/Scroll/Compose/Kana) */
    0x95, 0x05,       /*   Report Count (5) */
    0x75, 0x01,       /*   Report Size (1) */
    0x05, 0x08,       /*   Usage Page (LEDs) */
    0x19, 0x01,       /*   Usage Minimum (Num Lock) */
    0x29, 0x05,       /*   Usage Maximum (Kana) */
    0x91, 0x02,       /*   Output (Data, Variable, Absolute) */

    /* LED padding (3 bits) */
    0x95, 0x01,       /*   Report Count (1) */
    0x75, 0x03,       /*   Report Size (3) */
    0x91, 0x01,       /*   Output (Constant) */

    /* Key codes (6 bytes) */
    0x95, 0x06,       /*   Report Count (6) */
    0x75, 0x08,       /*   Report Size (8) */
    0x15, 0x00,       /*   Logical Minimum (0) */
    0x25, 0x65,       /*   Logical Maximum (101) */
    0x05, 0x07,       /*   Usage Page (Key Codes) */
    0x19, 0x00,       /*   Usage Minimum (0) */
    0x29, 0x65,       /*   Usage Maximum (101) */
    0x81, 0x00,       /*   Input (Data, Array) */

    0xC0,             /* End Collection */
};

/* ---------------------------------------------------------------------------
 * HID Keyboard report structure (8 bytes)
 * --------------------------------------------------------------------------- */
typedef struct __attribute__((packed)) {
    uint8_t modifier;       /* Modifier keys bitmap */
    uint8_t reserved;       /* Reserved (0x00) */
    uint8_t keys[6];        /* Key codes (up to 6 simultaneous) */
} hid_keyboard_report_t;

/* ---------------------------------------------------------------------------
 * Module state
 * --------------------------------------------------------------------------- */
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static bool s_connected = false;
static bool s_initialized = false;
static uint16_t s_hid_input_handle = 0;

/** Gesture-to-key mapping table */
static ble_gesture_key_map_t s_key_map[GESTURE_COUNT] = {
    [GESTURE_IDLE]   = { .key_code = HID_KEY_NONE,        .modifier = 0, .description = "idle (no key)" },
    [GESTURE_WAVE]   = { .key_code = HID_KEY_RIGHT_ARROW, .modifier = 0, .description = "wave -> Right Arrow" },
    [GESTURE_CIRCLE] = { .key_code = HID_KEY_ENTER,       .modifier = 0, .description = "circle -> Enter" },
    [GESTURE_PUNCH]  = { .key_code = HID_KEY_SPACE,       .modifier = 0, .description = "punch -> Space" },
};

/* Forward declarations */
static int ble_gap_event_handler(struct ble_gap_event *event, void *arg);
static void ble_host_task(void *param);

/* ---------------------------------------------------------------------------
 * GATT service definitions
 * --------------------------------------------------------------------------- */

/* HID Information characteristic value: version 1.11, country 0, flags 0x02 (normally connectable) */
static const uint8_t s_hid_info[] = { 0x11, 0x01, 0x00, 0x02 };

/* Battery level (always 100% for now) */
static uint8_t s_battery_level = 100;

/* HID control point (write-only from host) */
static uint8_t s_hid_control_point = 0;

/* Protocol mode: 1 = Report Protocol */
static uint8_t s_protocol_mode = 1;

/** Access callback for HID report map */
static int hid_report_map_access(uint16_t conn_handle, uint16_t attr_handle,
                                 struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        int rc = os_mbuf_append(ctxt->om, s_hid_report_map,
                                sizeof(s_hid_report_map));
        return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    return 0;
}

/** Access callback for HID information */
static int hid_info_access(uint16_t conn_handle, uint16_t attr_handle,
                           struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        int rc = os_mbuf_append(ctxt->om, s_hid_info, sizeof(s_hid_info));
        return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    return 0;
}

/** Access callback for HID control point */
static int hid_control_access(uint16_t conn_handle, uint16_t attr_handle,
                              struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
        if (len == 1) {
            os_mbuf_copydata(ctxt->om, 0, 1, &s_hid_control_point);
            ESP_LOGI(TAG, "HID control point: %d", s_hid_control_point);
        }
    }
    return 0;
}

/** Access callback for protocol mode */
static int hid_protocol_mode_access(uint16_t conn_handle, uint16_t attr_handle,
                                    struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        int rc = os_mbuf_append(ctxt->om, &s_protocol_mode, 1);
        return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    } else if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
        if (len == 1) {
            os_mbuf_copydata(ctxt->om, 0, 1, &s_protocol_mode);
        }
    }
    return 0;
}

/** Access callback for HID input report (keyboard report) */
static int hid_input_report_access(uint16_t conn_handle, uint16_t attr_handle,
                                   struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        /* Return empty report */
        hid_keyboard_report_t report = {0};
        int rc = os_mbuf_append(ctxt->om, &report, sizeof(report));
        return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    return 0;
}

/** Access callback for battery level */
static int battery_level_access(uint16_t conn_handle, uint16_t attr_handle,
                                struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        int rc = os_mbuf_append(ctxt->om, &s_battery_level, 1);
        return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    return 0;
}

/** Access callback for device info strings */
static int device_info_access(uint16_t conn_handle, uint16_t attr_handle,
                              struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    const char *str = (const char *)arg;
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        int rc = os_mbuf_append(ctxt->om, str, strlen(str));
        return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    return 0;
}

/* Device info strings */
static const char s_manufacturer[] = "SenseCore";
static const char s_model_number[] = "SC-1";
static const char s_fw_revision[]  = "1.0.0";
static const char s_pnp_id[]      = "\x02\xE5\x02\x01\xBB\x01\x00"; /* BT SIG, dummy VID/PID */

/*
 * GATT service table
 *
 * Services defined:
 *   - HID Service (0x1812)
 *   - Battery Service (0x180F)
 *   - Device Information Service (0x180A)
 */
static const struct ble_gatt_svc_def s_gatt_svcs[] = {
    /* HID Service */
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x1812),
        .characteristics = (struct ble_gatt_chr_def[]) {
            /* HID Information */
            {
                .uuid = BLE_UUID16_DECLARE(0x2A4A),
                .access_cb = hid_info_access,
                .flags = BLE_GATT_CHR_F_READ,
            },
            /* Report Map */
            {
                .uuid = BLE_UUID16_DECLARE(0x2A4B),
                .access_cb = hid_report_map_access,
                .flags = BLE_GATT_CHR_F_READ,
            },
            /* HID Control Point */
            {
                .uuid = BLE_UUID16_DECLARE(0x2A4C),
                .access_cb = hid_control_access,
                .flags = BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            /* Protocol Mode */
            {
                .uuid = BLE_UUID16_DECLARE(0x2A4E),
                .access_cb = hid_protocol_mode_access,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            /* HID Input Report (keyboard) */
            {
                .uuid = BLE_UUID16_DECLARE(0x2A4D),
                .access_cb = hid_input_report_access,
                .val_handle = &s_hid_input_handle,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                .descriptors = (struct ble_gatt_dsc_def[]) {
                    /* Report Reference Descriptor: Input, Report ID 1 */
                    {
                        .uuid = BLE_UUID16_DECLARE(0x2908),
                        .att_flags = BLE_ATT_F_READ,
                        .access_cb = hid_input_report_access,
                    },
                    { 0 },
                },
            },
            { 0 },  /* End of characteristics */
        },
    },
    /* Battery Service */
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x180F),
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = BLE_UUID16_DECLARE(0x2A19),
                .access_cb = battery_level_access,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
            },
            { 0 },
        },
    },
    /* Device Information Service */
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x180A),
        .characteristics = (struct ble_gatt_chr_def[]) {
            /* Manufacturer Name */
            {
                .uuid = BLE_UUID16_DECLARE(0x2A29),
                .access_cb = device_info_access,
                .arg = (void *)s_manufacturer,
                .flags = BLE_GATT_CHR_F_READ,
            },
            /* Model Number */
            {
                .uuid = BLE_UUID16_DECLARE(0x2A24),
                .access_cb = device_info_access,
                .arg = (void *)s_model_number,
                .flags = BLE_GATT_CHR_F_READ,
            },
            /* Firmware Revision */
            {
                .uuid = BLE_UUID16_DECLARE(0x2A26),
                .access_cb = device_info_access,
                .arg = (void *)s_fw_revision,
                .flags = BLE_GATT_CHR_F_READ,
            },
            /* PnP ID */
            {
                .uuid = BLE_UUID16_DECLARE(0x2A50),
                .access_cb = device_info_access,
                .arg = (void *)s_pnp_id,
                .flags = BLE_GATT_CHR_F_READ,
            },
            { 0 },
        },
    },
    { 0 },  /* End of services */
};

/* ---------------------------------------------------------------------------
 * BLE advertising
 * --------------------------------------------------------------------------- */

static void ble_start_advertising(void)
{
    struct ble_gap_adv_params adv_params;
    struct ble_hs_adv_fields fields;
    struct ble_hs_adv_fields rsp_fields;

    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;

    /* Advertise HID service UUID */
    ble_uuid16_t hid_uuid = BLE_UUID16_INIT(0x1812);
    fields.uuids16 = &hid_uuid;
    fields.num_uuids16 = 1;
    fields.uuids16_is_complete = 1;

    /* Appearance: HID Keyboard */
    fields.appearance = BLE_APPEARANCE_HID_KBD;
    fields.appearance_is_present = 1;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "Error setting adv fields: %d", rc);
        return;
    }

    /* Scan response with device name */
    memset(&rsp_fields, 0, sizeof(rsp_fields));
    rsp_fields.name = (uint8_t *)BLE_DEVICE_NAME;
    rsp_fields.name_len = strlen(BLE_DEVICE_NAME);
    rsp_fields.name_is_complete = 1;

    rc = ble_gap_adv_rsp_set_fields(&rsp_fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "Error setting scan response: %d", rc);
        return;
    }

    /* Advertising parameters: connectable, undirected */
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    adv_params.itvl_min = 0x20;   /* 20ms */
    adv_params.itvl_max = 0x40;   /* 40ms */

    rc = ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, BLE_HS_FOREVER,
                           &adv_params, ble_gap_event_handler, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Error starting advertising: %d", rc);
        return;
    }

    ESP_LOGI(TAG, "BLE advertising started as '%s'", BLE_DEVICE_NAME);
}

/* ---------------------------------------------------------------------------
 * GAP event handler
 * --------------------------------------------------------------------------- */

static int ble_gap_event_handler(struct ble_gap_event *event, void *arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            s_conn_handle = event->connect.conn_handle;
            s_connected = true;
            ESP_LOGI(TAG, "BLE connected (handle=%d)", s_conn_handle);

            /* Request security (encryption required for HID) */
            ble_gap_security_initiate(s_conn_handle);
        } else {
            ESP_LOGW(TAG, "BLE connection failed: %d", event->connect.status);
            s_connected = false;
            ble_start_advertising();
        }
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "BLE disconnected (reason=%d)",
                 event->disconnect.reason);
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        s_connected = false;
        ble_start_advertising();
        break;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        ESP_LOGD(TAG, "Advertising complete");
        ble_start_advertising();
        break;

    case BLE_GAP_EVENT_ENC_CHANGE:
        ESP_LOGI(TAG, "Encryption change: status=%d",
                 event->enc_change.status);
        break;

    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        /* Delete old bond and accept new pairing */
        struct ble_gap_conn_desc desc;
        ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc);
        ble_store_util_delete_peer(&desc.peer_id_addr);
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }

    case BLE_GAP_EVENT_SUBSCRIBE:
        ESP_LOGI(TAG, "Subscribe: handle=%d, cur_notify=%d",
                 event->subscribe.attr_handle,
                 event->subscribe.cur_notify);
        break;

    default:
        break;
    }

    return 0;
}

/* ---------------------------------------------------------------------------
 * NimBLE host sync and reset callbacks
 * --------------------------------------------------------------------------- */

static void ble_on_sync(void)
{
    /* Use best available address type */
    int rc = ble_hs_id_infer_auto(0, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Error determining address type: %d", rc);
        return;
    }

    /* Print our BLE address */
    uint8_t addr[6];
    uint8_t addr_type;
    ble_hs_id_infer_auto(0, &addr_type);
    ble_hs_id_copy_addr(addr_type, addr, NULL);
    ESP_LOGI(TAG, "BLE address: %02X:%02X:%02X:%02X:%02X:%02X",
             addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);

    ble_start_advertising();
}

static void ble_on_reset(int reason)
{
    ESP_LOGW(TAG, "BLE host reset: reason=%d", reason);
}

static void ble_host_task(void *param)
{
    ESP_LOGI(TAG, "NimBLE host task started");
    nimble_port_run();
    nimble_port_freertos_deinit();
}

/* ---------------------------------------------------------------------------
 * Public API
 * --------------------------------------------------------------------------- */

esp_err_t ble_gesture_init(void)
{
    if (s_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }

    int rc;

    /* Initialize NimBLE */
    rc = nimble_port_init();
    if (rc != ESP_OK) {
        ESP_LOGE(TAG, "NimBLE port init failed: %d", rc);
        return ESP_FAIL;
    }

    /* Configure the NimBLE host */
    ble_hs_cfg.sync_cb = ble_on_sync;
    ble_hs_cfg.reset_cb = ble_on_reset;

    /* Security settings for HID */
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;                  /* Secure Connections */
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    /* Initialize GATT services */
    ble_svc_gap_init();
    ble_svc_gatt_init();

    rc = ble_gatts_count_cfg(s_gatt_svcs);
    if (rc != 0) {
        ESP_LOGE(TAG, "GATT count config failed: %d", rc);
        return ESP_FAIL;
    }

    rc = ble_gatts_add_svcs(s_gatt_svcs);
    if (rc != 0) {
        ESP_LOGE(TAG, "GATT add services failed: %d", rc);
        return ESP_FAIL;
    }

    /* Set device name */
    ble_svc_gap_device_name_set(BLE_DEVICE_NAME);
    ble_svc_gap_device_appearance_set(BLE_APPEARANCE_HID_KBD);

    /* Start NimBLE host task */
    nimble_port_freertos_init(ble_host_task);

    s_initialized = true;

    ESP_LOGI(TAG, "BLE HID keyboard initialized");
    ESP_LOGI(TAG, "Gesture key mapping:");
    for (int i = 0; i < GESTURE_COUNT; i++) {
        ESP_LOGI(TAG, "  %s: %s", gesture_names[i], s_key_map[i].description);
    }

    return ESP_OK;
}

esp_err_t ble_gesture_send_key(gesture_class_t gesture)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!s_connected) {
        ESP_LOGD(TAG, "Not connected, cannot send key");
        return ESP_ERR_INVALID_STATE;
    }

    if (gesture >= GESTURE_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }

    const ble_gesture_key_map_t *mapping = &s_key_map[gesture];

    /* Skip if no key mapped (idle) */
    if (mapping->key_code == HID_KEY_NONE) {
        return ESP_OK;
    }

    /* Build keyboard report: key press */
    hid_keyboard_report_t report = {0};
    report.modifier = mapping->modifier;
    report.keys[0]  = mapping->key_code;

    /* Send key press notification */
    struct os_mbuf *om = ble_hs_mbuf_from_flat(&report, sizeof(report));
    if (om == NULL) {
        return ESP_ERR_NO_MEM;
    }

    int rc = ble_gatts_notify_custom(s_conn_handle, s_hid_input_handle, om);
    if (rc != 0) {
        ESP_LOGW(TAG, "Failed to send key press: %d", rc);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Key press: %s (0x%02X, mod=0x%02X)",
             mapping->description, mapping->key_code, mapping->modifier);

    /* Brief delay, then send key release (empty report) */
    vTaskDelay(pdMS_TO_TICKS(50));

    memset(&report, 0, sizeof(report));
    om = ble_hs_mbuf_from_flat(&report, sizeof(report));
    if (om == NULL) {
        return ESP_ERR_NO_MEM;
    }

    rc = ble_gatts_notify_custom(s_conn_handle, s_hid_input_handle, om);
    if (rc != 0) {
        ESP_LOGW(TAG, "Failed to send key release: %d", rc);
        return ESP_FAIL;
    }

    return ESP_OK;
}

bool ble_gesture_is_connected(void)
{
    return s_connected;
}

esp_err_t ble_gesture_set_key_map(gesture_class_t gesture,
                                  uint8_t key_code, uint8_t modifier)
{
    if (gesture >= GESTURE_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }

    s_key_map[gesture].key_code = key_code;
    s_key_map[gesture].modifier = modifier;

    ESP_LOGI(TAG, "Updated key map: gesture %d -> key=0x%02X, mod=0x%02X",
             gesture, key_code, modifier);

    return ESP_OK;
}

const ble_gesture_key_map_t *ble_gesture_get_key_map(gesture_class_t gesture)
{
    if (gesture >= GESTURE_COUNT) {
        return NULL;
    }
    return &s_key_map[gesture];
}

void ble_gesture_deinit(void)
{
    if (!s_initialized) return;

    if (s_connected) {
        ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    int rc = nimble_port_stop();
    if (rc == 0) {
        nimble_port_deinit();
    }

    s_initialized = false;
    s_connected = false;
    s_conn_handle = BLE_HS_CONN_HANDLE_NONE;

    ESP_LOGI(TAG, "BLE HID keyboard deinitialized");
}
