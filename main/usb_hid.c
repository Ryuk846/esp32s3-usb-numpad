/*
 * usb_hid.c
 * usb_hid module - TinyUSB set up and callbacks, and sending key reports on the interface the host selected
 * Reference: esp_tinyusb 2.4.0 / TinyUSB HID device API; HID 1.11 sec. 7.2 (SET_PROTOCOL, SET_REPORT)
 * Author: Armin Samaei
 */

#include "usb_descriptors.h"
#include "usb_hid.h"
#include "hid_reports.h"
#include "leds.h"
#include "esp_log.h"
#include "esp_err.h"
#include "tinyusb_default_config.h"
#include "tusb.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>

// TinyUSB Task's priority and core affinity
#define AS_TINYUSB_CUSTOM_TASK_PRIO 20
#define AS_TINYUSB_CUSTOM_TASK_AFFINITY 0 // Selected core 0 since keyboard_task and dedicated gpio are on core 1

static const char *TAG = "usb_hid";
/* boot_mode - Flag to indicate if in boot mode (Set to false when device is mounted or detached)
 * Read by keyboard_task and written by TinyUSB task
 */
static atomic_bool boot_mode;
// Keeps track of last sent boot mode (only R/W by keyboard_task)
static bool sent_boot_mode;
/* mount_count - atomic uint32_t to keep track of the current mount count (reattaches)
 * Read by keyboard_task and written by TinyUSB task
 */
static _Atomic uint32_t mount_count;
// Keeps track of last mount count on last send (keyboard_task R/W only)
static uint32_t sent_mount_count;
// Last sent keys state (local to keyboard_task)
static uint32_t sent_keys;
// Whether a wakeup was already requested this suspend (local to keyboard_task)
static bool wakeup_requested;

// Report arrays for ITF_BOOT and ITF_BITMAP
static uint8_t report_boot[HID_BOOT_REPORT_LEN];
static uint8_t report_bitmap[HID_BITMAP_REPORT_LEN];

/* Current LED visual (local to TinyUSB task)
 * set by host (numpadGUI.py) in tud_hid_set_report_cb,
 * restored by event_cb on attach and resume
 */
static leds_visual_config_t curr_visual = LEDS_RAINBOW_CHASE;

// USB event callback (tud_suspend_cb, tud_resume_cb, tud_mount_cb, and tud_umount_cb)
static void event_cb(tinyusb_event_t *event, void *arg) {
    (void)arg;
    switch (event->id) {
        case TINYUSB_EVENT_ATTACHED:
            atomic_fetch_add(&mount_count, 1); // Prevent stale sent_keys from before the remount blocking the first report
            atomic_store(&boot_mode, false);
            leds_set_visual(curr_visual);
            break;
        case TINYUSB_EVENT_DETACHED:
            atomic_store(&boot_mode, false);
            break;
        case TINYUSB_EVENT_SUSPENDED:
            leds_set_visual(LEDS_SLEEP_MODE);
            break;
        case TINYUSB_EVENT_RESUMED:
            leds_set_visual(curr_visual);
            break;
    }
}

// SET_PROTOCOL request callback (sets boot_mode from protocol. Protocol is wValue: 0 - Boot (in BIOS) and 1 - Report)
void tud_hid_set_protocol_cb(uint8_t instance, uint8_t protocol) {
    // Only ITF_BOOT because SET_PROTOCOL only applies to boot-subclass interfaces
    if (instance == ITF_BOOT) {
        atomic_store(&boot_mode, protocol == HID_PROTOCOL_BOOT);
    }
}

// GET_REPORT request callback (returning 0 stalls the request, as GET_REPORT is unsupported)
uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t *buffer, uint16_t reqlen) {
    (void) instance;
    (void) report_id;
    (void) report_type;
    (void) buffer;
    (void) reqlen;

    return 0;
}

// SET_REPORT request callback
void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t const *buffer, uint16_t bufsize) {
    (void) report_id; // Report ID not used in report descriptor
    switch (report_type) {
        // Handle numlock led (bit 0 of buffer[0])
        case HID_REPORT_TYPE_OUTPUT:
            if (bufsize == 1u) leds_set_numlock((bool) (buffer[0] & 0x1));
            break;
        // Handle LED visual change (ITF_SETTINGS only). LEDS_SLEEP_MODE is rejected since it's for suspend only
        case HID_REPORT_TYPE_FEATURE:
            if (instance == ITF_SETTINGS && bufsize == 1u && buffer[0] >= LEDS_OFF && buffer[0] <= LEDS_RAINBOW_CHASE) {
                curr_visual = (leds_visual_config_t)buffer[0];
                leds_set_visual(curr_visual);
            }
            break;
        default:
            break;
    }
}

void usb_hid_init(void) {
    ESP_LOGI(TAG, "USB initialization");
    tinyusb_config_t tusb_cfg = TINYUSB_DEFAULT_CONFIG(event_cb);
    // Pin TinyUSB task to core 0 at priority 20
    tusb_cfg.task = TINYUSB_TASK_CUSTOM(TINYUSB_DEFAULT_TASK_SIZE, AS_TINYUSB_CUSTOM_TASK_PRIO, AS_TINYUSB_CUSTOM_TASK_AFFINITY);

    tusb_cfg.descriptor.device = &desc_device;
    tusb_cfg.descriptor.full_speed_config = hid_configuration_descriptor;
    tusb_cfg.descriptor.string = hid_string_descriptor;
    tusb_cfg.descriptor.string_count = STRID_COUNT;

    ESP_ERROR_CHECK(tinyusb_driver_install(&tusb_cfg));
    ESP_LOGI(TAG, "USB initialization DONE");
}

void usb_hid_send_keys(uint32_t keys) {
    // Determine if this send succeeded
    bool send_ok = false;
    // Read atomics once into local
    bool mode = atomic_load(&boot_mode);
    uint32_t mount = atomic_load(&mount_count);
    if (!tud_mounted()) return;
    bool currently_suspended = tud_suspended();
    if (!currently_suspended) wakeup_requested = false;
    // Send only on change
    if (keys == sent_keys && mode == sent_boot_mode && mount == sent_mount_count) return;
    if (currently_suspended) {
        if (keys && !wakeup_requested) {
            wakeup_requested = true;
            // tinyusb_remote_wakeup checks if host enabled wakeup and is currently suspended then wakes up host
            esp_err_t err = tinyusb_remote_wakeup();
            if (err != ESP_OK) {
                ESP_LOGW(TAG, "tinyusb_remote_wakeup() did not return ESP_OK!");
            }
        }
        return;
    }
    if (mode) {
        hid_boot_report_build(keys, report_boot);
        if (tud_hid_n_report(ITF_BOOT, 0, report_boot, HID_BOOT_REPORT_LEN)) {
            send_ok = true;
        }
    }
    else {
        hid_bitmap_report_build(keys, report_bitmap);
        if (tud_hid_n_report(ITF_BITMAP, 0, report_bitmap, HID_BITMAP_REPORT_LEN)) {
            send_ok = true;
        }
    }
    // Update state of last sent values
    if (send_ok) {
        sent_keys = keys;
        sent_boot_mode = mode;
        sent_mount_count = mount;
    }
}
