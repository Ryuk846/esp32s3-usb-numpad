/*
 * keymatrix.h
 * keymatrix API: init and scan
 * Reference: ESP-IDF v6.0.2 Programming Guide, "Dedicated GPIO"
 * Author: Armin Samaei
 */

#ifndef KEYMATRIX_H
#define KEYMATRIX_H

#include <stdint.h>

// Number of keys in keymatrix
#define KEYMATRIX_NUM_KEYS 17

/**
 * @brief Set up GPIO pins as output and input for scanning the keyboard matrix.
 *
 * keymatrix_init must be called on the same core calling keymatrix_scan (Due to utilizing Dedicated GPIO).
 */
void keymatrix_init(void);

/**
 * @brief Scans keymatrix (5 rows by 4 columns) and returns state of keys
 *
 * @return Raw key state (bit 0 to bit 16 maps to 0x53(numlock) to 0x63(./delete)) + 15 bits of padding
 */
uint32_t keymatrix_scan(void);

#endif
