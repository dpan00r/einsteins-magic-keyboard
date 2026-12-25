idf_component_register(SRCS "kb_host.c" "scan_log.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES board bt nvs_flash)
