/*
 * usb_descriptors.h
 * usb_descriptors API: device, configuration, and string descriptors, plus interface and string indices.
 * Reference: USB 2.0 spec chapter 9; HID 1.11 (sec. 6.2.1 and Appendix B);
 * HID Usage Tables 1.7 (Keyboard/Keypad page 0x07, LED page 0x08, Vendor-defined page 0xFF00)
 * Author: Armin Samaei
 */

#ifndef USB_DESCRIPTORS_H
#define USB_DESCRIPTORS_H

#include "tusb.h" // umbrella header for TinyUSB

// Interface numbers (same as instance number as there are only HID interfaces used)
enum {
    ITF_BOOT,
    ITF_BITMAP,
    ITF_SETTINGS,
    ITF_COUNT
};

// String descriptor indices
enum {
    STRID_LANGID,
    STRID_MANUFACTURER,
    STRID_PRODUCT,
    STRID_SERIAL,
    STRID_ITF_BOOT,
    STRID_ITF_BITMAP,
    STRID_ITF_SETTINGS,
    STRID_CONFIG,
    STRID_COUNT
};

// Descriptors (Device, String and Configuration) passed to tinyusb_driver_install() via tinyusb_config_t
extern const tusb_desc_device_t desc_device;
extern const char *hid_string_descriptor[];
extern const uint8_t hid_configuration_descriptor[];

#endif
