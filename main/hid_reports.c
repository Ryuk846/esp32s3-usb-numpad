/*
 * hid_reports.c
 * hid_reports module, builds HID reports for either keyboard interface (ITF_BOOT or ITF_BITMAP).
 * The report descriptors are in usb_descriptors.c
 * Reference: HID 1.11 (Chapter 8, Appendix B, Appendix C); HID Usage Tables 1.7 (Chapter 10 and 11)
 * Author: Armin Samaei
 */

#include "hid_reports.h"
#include "keymatrix.h"
#include <string.h>
#include <stddef.h>

#define BOOT_MAX_KEYS 6u // 6 key rollover
#define ERROR_ROLLOVER 0x01u // Usage to signify too many keys for 6 key rollover
#define FIRST_USAGE 0x53u // Usage of bit 0 (Num Lock), bit n = FIRST_USAGE + n

void hid_boot_report_build(uint32_t keys, uint8_t report[HID_BOOT_REPORT_LEN]) {
    size_t count = 0;
    uint8_t *slots = &report[2];
    // Byte 0 (modifier = 0x00) and Byte 1 (reserved = 0x00)
    memset(report, 0, HID_BOOT_REPORT_LEN);
    for (size_t i = 0; i < KEYMATRIX_NUM_KEYS; i++) {
        if ((keys >> i) & 1u) {
            if (count == BOOT_MAX_KEYS) {
                // Exceeded 6 keys, Fill with 0-modifier, 0-reserved, 0x01 keycodes (ErrorRollOver)
                memset(slots, ERROR_ROLLOVER, BOOT_MAX_KEYS);
                return;
            }
            slots[count++] = FIRST_USAGE + i;
        }
    }
}

void hid_bitmap_report_build(uint32_t keys, uint8_t report[HID_BITMAP_REPORT_LEN]) {
    report[0] = 0xFF & keys; // keys 0-7
    report[1] = 0xFF & (keys >> 8); // keys 8-15
    report[2] = 0x01 & (keys >> 16); // key 16, + 7 bits padding (0)
}
