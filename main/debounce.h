/*
 * debounce.h
 * debounce API, provides per key debounce
 * Author: Armin Samaei
 */

#ifndef DEBOUNCE_H
#define DEBOUNCE_H

#include <stdint.h>

/* Scans to ignore a key after it changes (lockout)
 * For this set up: scan period is 200us(KEYBOARD_SCAN_PERIOD_US) -> 5ms lockout
 * Should choose at least 1ms, safe value is 5ms
 * Value must be less than or equal to 255 (uint8_t)
 */
#define DEBOUNCE_SCANS 25

/**
 * @brief Eager per key debounce
 * (a change is adopted immediately, then changes are locked out for DEBOUNCE_SCANS scans).
 *
 * debounce() must be called once at a fixed interval from one task
 *
 * @param[in] raw_keys The raw state of keys(from keymatrix_scan()),
 * bit 0 (0x53 - numlock) to bit 16 (0x63 - ./delete) + 15 bits of padding.
 *
 * @return Debounced state of keys, same bit layout as raw_keys
 */
uint32_t debounce(uint32_t raw_keys);

#endif
