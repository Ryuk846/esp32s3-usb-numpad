/*
 * usb_hid.h
 * usb_hid API: init and send keys over USB
 * Reference: esp_tinyusb 2.4.0 / TinyUSB HID device API; HID 1.11 sec. 7.2 (SET_PROTOCOL, SET_REPORT)
 * Author: Armin Samaei
 */

#ifndef USB_HID_H
#define USB_HID_H

#include <stdint.h>

/**
 * @brief Configure TinyUSB, and start the TinyUSB Task on core 0 (core 1 runs keyboard_task)
 *
 * Must be called after leds_start()
 */
void usb_hid_init(void);

/**
 * @brief Send state of keys over USB to host if the state of keys changed, protocol changed, or the device is remounted
 *
 * Must be called from one task only (not thread safe).
 * If host enabled remote wakeup before suspending, pressing a key in sleep will wake the host.
 * Sends on ITF_BOOT when the host selects boot protocol (SET_PROTOCOL, e.g. BIOS), otherwise on ITF_BITMAP.
 *
 * @param[in] keys The debounced state of keys (from debounce(keymatrix_scan())),
 * bit 0 (0x53 - numlock) to bit 16 (0x63 - ./delete) + 15 bits of padding.
 */
void usb_hid_send_keys(uint32_t keys);

#endif
