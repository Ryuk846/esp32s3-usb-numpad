/*
 * hid_reports.h
 * hid_reports API: build the HID reports for either keyboard interface (ITF_BOOT or ITF_BITMAP).
 * Reference: HID 1.11 (Chapter 8, Appendix B, Appendix C); HID Usage Tables 1.7 (Chapter 10 and 11)
 * Author: Armin Samaei
 */

#ifndef HID_REPORTS_H
#define HID_REPORTS_H

#include <stdint.h>

#define HID_BOOT_REPORT_LEN 8 // *in bytes* (ITF_BOOT) Modifier byte, reserved byte, 6 keycode bytes
#define HID_BITMAP_REPORT_LEN 3 // *in bytes* 17 keys (17 bits) + 7 padding bits

/**
 * @brief Builds INPUT HID report to send to host (used by tud_hid_n_report() for ITF_BOOT)
 *
 * When more than 6 keys are pressed, fills all 6 keycode bytes with ErrorRollOver (0x01)
 *
 * @param[in] keys The debounced keys state from debounce()
 *
 * @param[out] report USB HID report with structure as defined in boot_report_descriptor in usb_descriptors.c.
 * Byte 0 is modifier keys as a bitmap (always 0 as the numpad doesn't have modifier keys)
 * Byte 1 is reserved
 * Bytes 2 to 7 are for keycode array (filled with usages of pressed keys, unused slots are 0)
 */
void hid_boot_report_build(uint32_t keys, uint8_t report[HID_BOOT_REPORT_LEN]);

/**
 * @brief Builds INPUT HID report to send to host (used by tud_hid_n_report() for ITF_BITMAP)
 *
 * @param[in] keys The debounced keys state from debounce()
 *
 * @param[out] report USB HID report with structure as defined in bitmap_report_descriptor in usb_descriptors.c.
 * Bytes 0 to 2 are a bitmap of key states (mapping to usage 0x53 to 0x63) with 7 bits of padding.
 * Bit n = key n.
 */
void hid_bitmap_report_build(uint32_t keys, uint8_t report[HID_BITMAP_REPORT_LEN]);

#endif
