# The search log is shared with the keyboard-host firmware.
idf_component_register(SRCS "main.c" "kb_host.c" "kb_device.c" "status_led.c"
                            "../../keyboard-host/src/scan_log.c"
                       INCLUDE_DIRS "." "../../keyboard-host/src"
                       REQUIRES bt esp_hid esp_timer nvs_flash esp_driver_gpio)
