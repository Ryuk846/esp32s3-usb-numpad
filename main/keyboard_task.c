/*
 * keyboard_task.c
 * keyboard_task module - Set up keyboard_task and call it every 0.2ms with a GPTimer
 * keyboard_task calls usb_hid_send_keys(debounce(keymatrix_scan()))
 * Reference: ESP-IDF "GPTimer", FreeRTOS direct-to-task notifications
 * Author: Armin Samaei
 */

#include "usb_hid.h"
#include "debounce.h"
#include "keymatrix.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gptimer.h"
#include "esp_err.h"
#include "esp_attr.h"
#include <stdbool.h>

// Macros for setup of Keyboard Task
#define KEYBOARD_TASK_STACK_SIZE 4096 // Unit: bytes
#define KEYBOARD_TASK_PRIORITY 20
#define KEYBOARD_TASK_CORE 1 // Pinned to core 1 since keymatrix uses dedicated gpio
#define KEYBOARD_SCAN_PERIOD_US 200 // Assumes resolution_hz = 1MHz clock (1 tick = 1us)

// Keyboard Task (static allocations)
static StackType_t s_keyboard_task_stack[KEYBOARD_TASK_STACK_SIZE];
static StaticTask_t s_keyboard_task_tcb;
static TaskHandle_t s_keyboard_task = NULL;

// Handle of GPTimer peripheral
static gptimer_handle_t gptimer;

/*
 * The callback to run in the GPTimer interrupt.
 * Intended mechanism: The GPTimer ISR periodically wakes the keyboard task to run using
 * a FreeRTOS direct-to-task notification which FreeRTOS docs describe as a faster and lighter
 * alternative to a binary semaphore. The purpose is to have finer and more consistent
 * control over execution of keyboard task. Placed in Internal RAM to avoid flash-cache-miss delay.
 */
static bool IRAM_ATTR on_alarm_cb(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *ctx) {
    BaseType_t woken = pdFALSE;
    // woken is set to pdTRUE if notified task has higher priority than the task the ISR interrupted
    vTaskNotifyGiveFromISR(s_keyboard_task, &woken);
    // Returning true asks for a context switch upon GPTimer ISR exit (portYIELD_FROM_ISR())
    return woken == pdTRUE;
}

// Keyboard task, notified by GPTimer
static void keyboard_task(void *arg) {
    (void) arg;
    s_keyboard_task = xTaskGetCurrentTaskHandle();
    // GPIO ready before the first scan
    keymatrix_init();
    /* Use GPTimer hardware peripheral for periodic calls to keyboard task.
     * The GPTimer set up is handled in keyboard_task() instead of keyboard_task_init().
     * The reason is gptimer_register_event_callbacks() registers the interrupt on the core
     * that calls it. app_main runs on core 0, so the set up happens inside keyboard_task
     * to keep the keyboard_task and the GPTimer ISR on the same core (1).
     */
    gptimer_config_t timer_config = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1 * 1000 * 1000 // 1 MHz (1us period)
    };
    ESP_ERROR_CHECK(gptimer_new_timer(&timer_config, &gptimer));
    gptimer_alarm_config_t alarm_config = {
        .reload_count = 0, // Reload to count = 0 after alarm
        .alarm_count = KEYBOARD_SCAN_PERIOD_US, // Alarm period set at 0.2ms
        .flags.auto_reload_on_alarm = true,
    };
    ESP_ERROR_CHECK(gptimer_set_alarm_action(gptimer, &alarm_config));
    gptimer_event_callbacks_t cbs = {
        .on_alarm = on_alarm_cb // Use this callback upon GPTimer alarm
    };
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(gptimer, &cbs, NULL));
    ESP_ERROR_CHECK(gptimer_enable(gptimer));

    /* Start GPTimer after xTaskGetCurrentTaskHandle(),
     * as the GPTimer interrupt uses the task handle to notify.
     */
    ESP_ERROR_CHECK(gptimer_start(gptimer));

    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY); // Sleep until alarm
        /*
         * 1. Scan the keymatrix (uses dedicated GPIO), return uint32_t (bit 0 to bit 16)
         * representing 0x53 to 0x63 usage of keyboard page of USB
         * 2. Debounce the keys (eager per key debounce with lockout mechanism)
         * 3. Send on HID interface (ITF_BOOT or ITF_BITMAP, depending on host's SET_PROTOCOL)
         */
        usb_hid_send_keys(debounce(keymatrix_scan()));
    }
}

void keyboard_task_init(void) {
    xTaskCreateStaticPinnedToCore(
        keyboard_task,
        "keyboard_task",
        KEYBOARD_TASK_STACK_SIZE,
        NULL,
        KEYBOARD_TASK_PRIORITY,
        s_keyboard_task_stack,
        &s_keyboard_task_tcb,
        KEYBOARD_TASK_CORE);
}
