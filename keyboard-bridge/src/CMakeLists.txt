idf_component_register(SRCS "main.c" "apple_keys.c" "assistant.c" "typist.c" "us_layout.c"
                       REQUIRES board kb_device kb_host makes_sense esp_timer)
