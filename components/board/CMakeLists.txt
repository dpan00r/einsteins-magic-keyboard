idf_component_register(SRCS "bluetooth.c" "boot_button.c" "status_led.c"
                       INCLUDE_DIRS "include"
                       REQUIRES bt
                       PRIV_REQUIRES nvs_flash esp_driver_gpio)
