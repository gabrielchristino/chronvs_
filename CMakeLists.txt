cmake_minimum_required(VERSION 3.16.0)

# Chronvs targets the ESP32-2424S012C (ESP32-C3, GC9A01 240 x 240).
set(SDKCONFIG_DEFAULTS "${CMAKE_SOURCE_DIR}/sdkconfig.c3.defaults")
# An environment may add its own defaults (board_build.cmake_extra_args).
if(CHRONVS_EXTRA_DEFAULTS)
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_SOURCE_DIR}/${CHRONVS_EXTRA_DEFAULTS}")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(DEPENDENCIES_LOCK "${CMAKE_SOURCE_DIR}/dependencies.c3.lock")
project(chronvs_c3)
idf_component_get_property(chronvs_lvgl lvgl__lvgl COMPONENT_LIB)
target_compile_definitions(${chronvs_lvgl} PUBLIC
    LV_KCONFIG_IGNORE
    LV_CONF_PATH=${CMAKE_SOURCE_DIR}/src/c3/lv_conf.h)
