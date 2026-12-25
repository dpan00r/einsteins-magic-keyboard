cmake_minimum_required(VERSION 3.16)
list(APPEND EXTRA_COMPONENT_DIRS ../components/board ../components/kb_device ../components/kb_host
     ../components/makes_sense)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
set(PROJECT_VER "0.1.0")
project(keyboard_bridge)

# btc_sdp.c in ESP-IDF 6.0.1 reads one element past an array. Without this, -O2
# assumes that never happens and the build stops with an error.
idf_component_get_property(bt_lib bt COMPONENT_LIB)
target_compile_options(${bt_lib} PRIVATE -fno-aggressive-loop-optimizations)
