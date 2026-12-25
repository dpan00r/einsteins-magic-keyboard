idf_component_register(SRCS "main.c" "apple_keys.c"
                       REQUIRES board kb_device kb_host esp_timer esp_driver_gpio)
