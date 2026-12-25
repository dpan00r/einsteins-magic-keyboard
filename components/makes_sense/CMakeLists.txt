file(GLOB sources "engine/*.c" "keyboard/*.c")
idf_component_register(SRCS ${sources} "data.c"
                       INCLUDE_DIRS "engine" "keyboard" "include")
target_compile_definitions(${COMPONENT_LIB} PRIVATE "DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/data\"")
