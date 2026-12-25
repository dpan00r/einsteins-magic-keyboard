idf_component_register(SRCS "main.c" "keymap.c"
                       INCLUDE_DIRS "."
                       REQUIRES board kb_host esp_driver_gpio)
