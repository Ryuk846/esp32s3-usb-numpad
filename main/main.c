/*
 * main.c
 * Initializes LED module, USB HID module and starts keyboard_task
 * Author: Armin Samaei
 */

#include "board_pins.h"
#include "keyboard_task.h"
#include "driver/gpio.h"
#include "usb_hid.h"
#include "leds.h"

void app_main(void)
{
    // Set up LED task and queue first since the USB callbacks will post to LED queue
    leds_start(LED_STRIP_GPIO);
    // Configure TinyUSB and set up its task
    usb_hid_init();
    // Start keyboard_task (the task also sets up the GPTimer and keymatrix module)
    keyboard_task_init();

    // app_main returns here. keyboard_task, leds_task, and TinyUSB task keep running
}
