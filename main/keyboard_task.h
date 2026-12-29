/*
 * keyboard_task.h
 * keyboard_task API: init
 * Reference: ESP-IDF "GPTimer", FreeRTOS direct-to-task notifications
 * Author: Armin Samaei
 */

#ifndef KEYBOARD_TASK_H
#define KEYBOARD_TASK_H

/**
 * @brief Creates keyboard_task pinned to core 1
 * which scans, debounces, and sends keys over USB every 0.2ms
 *
 * Must be called once.
 * The task itself sets up keymatrix and GPTimer that wakes it.
 */
void keyboard_task_init(void);

#endif
