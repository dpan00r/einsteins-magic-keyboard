cmake_minimum_required(VERSION 3.16)
list(APPEND EXTRA_COMPONENT_DIRS ../components/board ../components/kb_host)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# Set here because ESP-IDF otherwise reads it from git, which fails while the
# parent repository has no commits.
set(PROJECT_VER "0.1.0")
project(keyboard_host)
