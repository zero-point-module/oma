cmake_minimum_required(VERSION 3.16)

set(OMAY_DIR "" CACHE PATH "Absolute path to the pinned Omay UI module")
set(LVGL_DIR "" CACHE PATH "Path to the pinned LVGL 9.5.0 source")

if(NOT EXISTS "${OMAY_DIR}/platform/esp32/oma_ui_component.cmake")
    message(FATAL_ERROR "OMAY_DIR does not contain the Omay ESP32 source export: ${OMAY_DIR}")
endif()
if(NOT EXISTS "${LVGL_DIR}/idf_component.yml")
    message(FATAL_ERROR "LVGL_DIR does not contain the pinned LVGL ESP-IDF component: ${LVGL_DIR}")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(oma)
