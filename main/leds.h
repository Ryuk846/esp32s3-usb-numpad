/*
 * leds.h
 * leds API: start, set visual, and set Num Lock LED
 * Reference: WS2812B datasheet; ESP-IDF "RMT"
 * Author: Armin Samaei
 */

#ifndef LEDS_H
#define LEDS_H

#include "driver/gpio.h"
#include <stdbool.h>

// Specific LED setup
#define LEDS_DMA_MEM_SIZE (LEDS_NUM * 24) // 24 symbols (bits) per LED
#define LEDS_RESOLUTION_RMT_HZ (10000000) // 10MHz, 0.1 us per tick
#define LEDS_NUM 17
#define LEDS_STRIP_PIXELS_SIZE (LEDS_NUM * 3)
#define LEDS_MAX_BRIGHTNESS 0x20 // Per color channel for solid colors, r + g + b for rainbow chase
#define LEDS_RESET_TIME_US 300
#define LEDS_NUM_LOCK_KEY_PIXEL_INDEX 0 // LED index of Num Lock key

// LED symbol macros (WS2812b)
#define LEDS_BIT_0_TH_US 0.3
#define LEDS_BIT_0_TL_US 0.9
#define LEDS_BIT_1_TH_US 0.8
#define LEDS_BIT_1_TL_US 0.6

// numpadGUI.py uses the ordering specified below
typedef enum {
    LEDS_SLEEP_MODE, // All LEDs off
    LEDS_OFF, // All LEDs off, except Num Lock when it's on
    LEDS_WHITE,
    LEDS_RED,
    LEDS_GREEN,
    LEDS_BLUE,
    LEDS_RAINBOW_CHASE
} leds_visual_config_t;

/**
 * @brief Set up LED Queue, and start LED task
 *
 * Must be called once before calling either leds_set_*()
 *
 * @param[in] gpio GPIO connected to LED_STRIP's DIN pin
 */
void leds_start(gpio_num_t gpio);

/**
 * @brief Change visual of all LEDs
 *
 * Non-blocking, thread-safe, but not to be called from ISR.
 * Handles turning off LEDs as well.
 *
 * @param[in] v leds_visual_config_t's value
 */
void leds_set_visual(leds_visual_config_t v);

/**
 * @brief Turns the Num Lock key's LED on or off
 *
 * Non-blocking, thread-safe, but not to be called from ISR
 *
 * @param[in] state true = Num Lock LED on (white, or green when the visual is LEDS_WHITE),
 * false = Num Lock LED off (off means the set visual isn't affected)
 */
void leds_set_numlock(bool state);

#endif
