# The LED code is shared with the keyboard-host firmware.
idf_component_register(SRCS "main.c" "kb_device.c"
                            "../../keyboard-host/src/status_led.c"
                       INCLUDE_DIRS "." "../../keyboard-host/src"
                       REQUIRES bt esp_hid nvs_flash esp_driver_gpio)
