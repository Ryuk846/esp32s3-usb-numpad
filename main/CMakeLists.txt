idf_component_register(
    SRCS "main.c" "usb_descriptors.c" "keymatrix.c" "hid_reports.c" "usb_hid.c" "leds.c" "debounce.c" "keyboard_task.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_rmt esp_timer esp_driver_gptimer
    )
