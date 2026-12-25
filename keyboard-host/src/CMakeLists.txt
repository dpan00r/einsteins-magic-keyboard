idf_component_register(SRCS "main.c" "kb_host.c" "keymap.c" "scan_log.c"
                            "status_led.c"
                       INCLUDE_DIRS "."
                       REQUIRES bt nvs_flash esp_driver_gpio)
