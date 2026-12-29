/*
 * keymatrix.c
 * Keymatrix module - Scans the 5 rows by 4 columns key matrix
 * with dedicated GPIO bundles and returns a 17-bit key state
 * Reference: ESP-IDF v6.0.2 Programming Guide, "Dedicated GPIO"
 * Author: Armin Samaei
 */

#include "board_pins.h"
#include "keymatrix.h"
#include "driver/gpio.h"
#include "driver/dedic_gpio.h"
#include "esp_err.h"
#include "esp_rom_sys.h"

// Pin order from board_pins.h, index n = column/row n in keymap
static const int col_pins[] = MATRIX_COL_PINS;
static const int row_pins[] = MATRIX_ROW_PINS;

#define ARRAY_LEN(x) (sizeof(x) / sizeof((x)[0]))
#define NUM_COLS ARRAY_LEN(col_pins)
#define NUM_ROWS ARRAY_LEN(row_pins)
#define NO_KEY (-1)

/* keymap
 * A mapping of keymatrix's [row][col] to a bitnumber
 * (matching usage 0x53 to 0x63 - bit 0 to bit 16 of uint32_t)
 * NO_KEY represents no physical switch in the keymatrix circuitry
 */
static const int8_t keymap[NUM_ROWS][NUM_COLS] = {
 {0, 1, 2, 3}, // num_lock, divide, multiply, subtract
 {12, 13, 14, 4}, // 7, 8, 9, add
 {9, 10, 11, NO_KEY}, // 4, 5, 6, NO_KEY
 {6, 7, 8, 5}, // 1, 2, 3, enter
 {15, NO_KEY,  16, NO_KEY} // 0, NO_KEY, ./del, NO_KEY
};

// Dedicated GPIO bundle handles (rows and columns)
static dedic_gpio_bundle_handle_t col_bundle;
static dedic_gpio_bundle_handle_t row_bundle;

// Bundle mask to select all columns (bit n = column n in col_pins)
static const uint32_t col_all = (1u << NUM_COLS) - 1u;

void keymatrix_init(void) {
    // The Keymatrix circuitry uses push-pull outputs since it has a diode on every path from row to column
    const dedic_gpio_bundle_config_t col_bundle_cfg = {
        .gpio_array = col_pins,
        .array_size = NUM_COLS,
        .flags = { .out_en = 1 }
    };
    const dedic_gpio_bundle_config_t row_bundle_cfg = {
        .gpio_array = row_pins,
        .array_size = NUM_ROWS,
        .flags = { .in_en = 1, .in_invert = 1 } // Inversion done so 1 = pressed (rows are active low)
    };
    ESP_ERROR_CHECK(dedic_gpio_new_bundle(&col_bundle_cfg, &col_bundle));
    ESP_ERROR_CHECK(dedic_gpio_new_bundle(&row_bundle_cfg, &row_bundle));
    // Enable pullup on GPIO input (rows), Dedicated GPIO don't configure pullup
    for (size_t i = 0; i < NUM_ROWS; i++) {
        ESP_ERROR_CHECK(gpio_set_pull_mode(row_pins[i], GPIO_PULLUP_ONLY));
    }
    // Start columns at high in startup state (signifying none selected)
    dedic_gpio_bundle_write(col_bundle, col_all, col_all);
}

uint32_t keymatrix_scan(void) {
    uint32_t keys = 0;
    for (size_t c = 0; c < NUM_COLS; c++) {
        // Drive one column low (one selected)
        dedic_gpio_bundle_write(col_bundle, col_all, col_all & ~(1u << c));
        // Let the state settle (5 microseconds) before reading (busy wait, not yielding to another task)
        esp_rom_delay_us(5);
        // Read state of row pins (since in_invert = 1, 1 represents pressed)
        uint32_t pressed_rows = dedic_gpio_bundle_read_in(row_bundle);
        for (size_t r = 0; r < NUM_ROWS; r++) {
            int8_t bit = keymap[r][c];
            // Check if button pressed on [row][column] of keymatrix
            if (bit != NO_KEY && (pressed_rows & (1u << r))) {
                keys |= 1u << bit;
            }
        }
    }
    return keys; // Bit n set is key n pressed
}
