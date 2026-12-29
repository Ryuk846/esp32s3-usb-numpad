/*
 * leds.c
 * leds module - Drives the WS2812B LED strip with RMT using DMA. A task handles
 * receiving visual updates and Num Lock LED state over a queue to prevent blocking
 * in TinyUSB callbacks.
 * Reference: WS2812B datasheet; ESP-IDF "RMT".
 * led_strip_hsv2rgb adaptation from examples/peripherals/rmt/led_strip/main/led_strip_example_main.c
 * Author: Armin Samaei
 */

#include "leds.h"
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include <string.h>


// For setup of LED Task (static)
#define LED_TASK_STACK_SIZE 3072 // Unit: bytes
#define LED_TASK_PRIORITY 2
#define LED_TASK_AFFINITY 0

// For setup of LED FreeRTOS Queue (static)
#define LED_QUEUE_BUFFER_LENGTH 5
#define LED_QUEUE_ELEMENT_SIZE (sizeof(leds_msg_t))

// Animation changes LEDs visual at this period
#define LED_ANIMATION_FRAME_MS 20

typedef struct {
    rmt_channel_handle_t tx_chan;
    rmt_encoder_handle_t bytes_encoder;
    uint8_t led_strip_pixels[LEDS_STRIP_PIXELS_SIZE];
    rmt_transmit_config_t tx_config;
    uint64_t last_tx_done_us;
} led_rmt_t;

typedef enum {
    LEDS_MSG_SET_VISUAL,
    LEDS_MSG_SET_NUMLOCK
} leds_msg_type_t;

typedef struct {
    leds_msg_type_t type;
    union {
        leds_visual_config_t visual;
        bool numlock;
    };
} leds_msg_t;


static led_rmt_t leds_state = { .tx_chan = NULL,
    .tx_config = { .loop_count = 0 }
};

// LED Task (static allocations)
static StackType_t s_leds_task_stack[LED_TASK_STACK_SIZE];
static StaticTask_t s_leds_task_tcb;
static TaskHandle_t s_leds_task = NULL;

// LED Queue (static allocations)
static uint8_t s_leds_queue_buffer[LED_QUEUE_BUFFER_LENGTH * LED_QUEUE_ELEMENT_SIZE]; // Actual Queue buffer
static StaticQueue_t s_leds_queue_qcb; // Holds queue structure info
static QueueHandle_t s_leds_queue;

// State of current LEDs (Visual)
static bool animating = false;
static uint32_t offset = 0; // For Rainbow Chase hues to change between frames
static leds_visual_config_t visual = LEDS_OFF;
static bool numlock = false;

// Setup RMT channel, bytes encoder, establish symbols needed, etc
static void leds_init(gpio_num_t num_gpio) {
    // Install the RMT TX channel
    rmt_tx_channel_config_t tx_chan_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT, // APB clock
        .gpio_num = num_gpio,
        .mem_block_symbols = LEDS_DMA_MEM_SIZE, // DMA buffer size in symbols, one frame fits (LEDS_NUM x 24 bits)
        .resolution_hz = LEDS_RESOLUTION_RMT_HZ,
        .trans_queue_depth = 1, // One is enough for all LEDs to be sent (also allows control of reset time)
        .flags.invert_out = false,
        .flags.with_dma = true // Using DMA to avoid large number of interrupts and wasted CPU time
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&tx_chan_config, &(leds_state.tx_chan)));

    rmt_bytes_encoder_config_t led_bytes_encoder_config = {
        .bit0 = {
            .level0 = 1,
            .duration0 = LEDS_BIT_0_TH_US * LEDS_RESOLUTION_RMT_HZ / 1000000, // Unit: ticks
            .level1 = 0,
            .duration1 = LEDS_BIT_0_TL_US * LEDS_RESOLUTION_RMT_HZ / 1000000
        },
        .bit1 = {
            .level0 = 1,
            .duration0 = LEDS_BIT_1_TH_US * LEDS_RESOLUTION_RMT_HZ / 1000000,
            .level1 = 0,
            .duration1 = LEDS_BIT_1_TL_US * LEDS_RESOLUTION_RMT_HZ / 1000000
        },
        .flags.msb_first = true // WS2812B reads MSb first
    };
    ESP_ERROR_CHECK(rmt_new_bytes_encoder(&led_bytes_encoder_config, &(leds_state.bytes_encoder)));

    // Enable RMT TX channel
    ESP_ERROR_CHECK(rmt_enable(leds_state.tx_chan));
}

// Simple helper to set a pixel in led_strip_pixels[] to an RGB value
static void set_pixel(int i, uint8_t r, uint8_t g, uint8_t b) {
    // WS2812b receives GRB order
    leds_state.led_strip_pixels[i * 3 + 0] = g;
    leds_state.led_strip_pixels[i * 3 + 1] = r;
    leds_state.led_strip_pixels[i * 3 + 2] = b;
}

/*
 * Simple helper for HSV to RGB conversion
 * Adapted from ESP-IDF v6.0.2 example
 *
 * examples/peripherals/rmt/led_strip/main/led_strip_example_main.c
 *  (Espressif Systems, Unlicense OR CC0-1.0).
 * Changes: Integer-only maths, static
 */
static void hsv_to_rgb(uint32_t h, uint32_t s, uint32_t v, uint32_t *r, uint32_t *g, uint32_t *b) {
    h %= 360;
    uint32_t rgb_max = v * 255 / 100;
    uint32_t rgb_min = rgb_max * (100 - s) / 100;

    uint32_t i = h / 60;
    uint32_t diff = h % 60;

    uint32_t rgb_adj = (rgb_max - rgb_min) * diff / 60;

    switch (i) {
        case 0:
            *r = rgb_max;
            *g = rgb_min + rgb_adj;
            *b = rgb_min;
            break;
        case 1:
            *r = rgb_max - rgb_adj;
            *g = rgb_max;
            *b = rgb_min;
            break;
        case 2:
            *r = rgb_min;
            *g = rgb_max;
            *b = rgb_min + rgb_adj;
            break;
        case 3:
            *r = rgb_min;
            *g = rgb_max - rgb_adj;
            *b = rgb_max;
            break;
        case 4:
            *r = rgb_min + rgb_adj;
            *g = rgb_min;
            *b = rgb_max;
            break;
        case 5:
            *r = rgb_max;
            *g = rgb_min;
            *b = rgb_max - rgb_adj;
            break;
    }
}

/*
 * leds_show() Change LEDs to one of the leds_visual_config_t's values.
 * Handles turning off LEDs, numlock LED, as well.
 * Ensure that at least LEDS_RESET_TIME_US has passed between transmissions (reset symbol)
 */
static void leds_show(void) {
    // Ensure that led_strip_pixels is not modified while not yet transmitted
    rmt_tx_wait_all_done(leds_state.tx_chan, portMAX_DELAY);
    leds_state.last_tx_done_us = esp_timer_get_time();
    // Configure visual (modify led_strip_pixels)
    uint32_t r, g, b;
    switch (visual) {
        case LEDS_SLEEP_MODE:
        case LEDS_OFF:
            memset(leds_state.led_strip_pixels, 0, LEDS_STRIP_PIXELS_SIZE);
            break;
        case LEDS_WHITE:
            memset(leds_state.led_strip_pixels, LEDS_MAX_BRIGHTNESS, LEDS_STRIP_PIXELS_SIZE);
            break;
        case LEDS_RED:
            for (int i = 0; i < LEDS_NUM; i++) {
                set_pixel(i, LEDS_MAX_BRIGHTNESS, 0, 0);
            }
            break;
        case LEDS_GREEN:
            for (int i = 0; i < LEDS_NUM; i++) {
                set_pixel(i, 0, LEDS_MAX_BRIGHTNESS, 0);
            }
            break;
        case LEDS_BLUE:
            for (int i = 0; i < LEDS_NUM; i++) {
                set_pixel(i, 0, 0, LEDS_MAX_BRIGHTNESS);
            }
            break;
        case LEDS_RAINBOW_CHASE:
            for (int i = 0; i < LEDS_NUM; i++) {
                uint32_t hue = i * 360 / LEDS_NUM + offset;
                hsv_to_rgb(hue, 100, 100, &r, &g, &b);
                // Scale LED brightness so that r + g + b is about LEDS_MAX_BRIGHTNESS (same as static color option)
                uint32_t sum = r + g + b;
                set_pixel(
                    i,
                    r * LEDS_MAX_BRIGHTNESS / sum,
                    g * LEDS_MAX_BRIGHTNESS / sum,
                    b * LEDS_MAX_BRIGHTNESS / sum);
            }
            // Update starting hue for next frame of rainbow chase (5 degrees offset)
            offset = (offset + 5) % 360;
            break;
    }
    if (numlock && visual != LEDS_SLEEP_MODE) {
        if (visual == LEDS_WHITE) {
            // Green, since white wouldn't be visible on the white visual
            set_pixel(LEDS_NUM_LOCK_KEY_PIXEL_INDEX, 0, LEDS_MAX_BRIGHTNESS, 0);
        }
        else {
            // White
            set_pixel(LEDS_NUM_LOCK_KEY_PIXEL_INDEX, LEDS_MAX_BRIGHTNESS, LEDS_MAX_BRIGHTNESS, LEDS_MAX_BRIGHTNESS);
        }
    }
    // Ensure at least LEDS_RESET_TIME_US passed after rmt_tx_wait_all_done(), the reset symbol for WS2812b
    uint64_t diff = esp_timer_get_time() - leds_state.last_tx_done_us;
    if (diff < LEDS_RESET_TIME_US) {
        esp_rom_delay_us(LEDS_RESET_TIME_US - diff);
    }
    ESP_ERROR_CHECK(rmt_transmit(
        leds_state.tx_chan,
        leds_state.bytes_encoder,
        leds_state.led_strip_pixels,
        LEDS_STRIP_PIXELS_SIZE,
        &(leds_state.tx_config)));
}

// LED task
static void leds_task(void *arg) {
    gpio_num_t gpio = (gpio_num_t)(intptr_t)arg;
    leds_init(gpio);
    BaseType_t xReturn;
    leds_msg_t msg;

    while (1) {
        // Receives leds_msg_t (LED change visual events) from Static FreeRTOS queue
        TickType_t wait = animating ? pdMS_TO_TICKS(LED_ANIMATION_FRAME_MS) : portMAX_DELAY;
        xReturn = xQueueReceive(s_leds_queue, &msg, wait);
        if (xReturn == pdTRUE) {
            // Process msg from Queue
            if (msg.type == LEDS_MSG_SET_NUMLOCK) {
                numlock = msg.numlock; // Update numlock state
            }
            else {
                visual = msg.visual; // Update visual
                animating = (visual == LEDS_RAINBOW_CHASE);
            }
        }
        // Send to rmt queue the new LED pixels state
        leds_show();
    }
}

// Setup LED Queue, and start LED task
void leds_start(gpio_num_t gpio) {
    // Setup LED Queue (static)
    s_leds_queue = xQueueCreateStatic(
        LED_QUEUE_BUFFER_LENGTH,
        LED_QUEUE_ELEMENT_SIZE,
        &(s_leds_queue_buffer[0]),
        &s_leds_queue_qcb);
    // Setup LED task (static)
    s_leds_task = xTaskCreateStaticPinnedToCore(
        leds_task,
        "leds_task",
        LED_TASK_STACK_SIZE,
        (void *)(intptr_t)gpio, // Pass gpio number
        LED_TASK_PRIORITY,
        s_leds_task_stack, // Stack to be used by LEDs Task
        &s_leds_task_tcb, // Task Control Block for LEDs Task
        LED_TASK_AFFINITY);
}

void leds_set_visual(leds_visual_config_t v) {
    leds_msg_t msg = {
        .type = LEDS_MSG_SET_VISUAL,
        .visual = v
    };
    // Sending doesn't block, large enough queue size is chosen to prevent dropping visual updates
    xQueueSend(s_leds_queue, &msg, 0);
}

void leds_set_numlock(bool state) {
    leds_msg_t msg = {
        .type = LEDS_MSG_SET_NUMLOCK,
        .numlock = state
    };
    // Sending doesn't block, large enough queue size is chosen to prevent dropping Num Lock updates
    xQueueSend(s_leds_queue, &msg, 0);
}
