/*
 * board_pins.h
 * Board pin assignments
 * Author: Armin Samaei
 */

#ifndef BOARD_PINS_H
#define BOARD_PINS_H

#include "driver/gpio.h"

#define LED_STRIP_GPIO GPIO_NUM_37
/*
 * The order of the pins matters, they map to the 2D keymatrix (keymap in keymatrix.c)
 * columns, (GPIO_NUM_9) is leftmost column
 * rows, (GPIO_NUM_14) is topmost row
 */
#define MATRIX_COL_PINS {GPIO_NUM_9, GPIO_NUM_46, GPIO_NUM_3, GPIO_NUM_8}
#define MATRIX_ROW_PINS {GPIO_NUM_14, GPIO_NUM_13, GPIO_NUM_12, GPIO_NUM_11, GPIO_NUM_10}

#endif
