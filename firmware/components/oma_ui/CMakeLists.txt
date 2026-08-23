if(NOT DEFINED OMAY_DIR AND DEFINED ENV{OMAY_DIR})
    set(OMAY_DIR "$ENV{OMAY_DIR}")
endif()
if(NOT DEFINED OMAY_DIR)
    message(FATAL_ERROR "OMAY_DIR must point to the production Omay module")
endif()

include("${OMAY_DIR}/platform/esp32/oma_ui_component.cmake")

set(OMAY_EXPECTED_CONTENT_SHA256
    "cc0664639f6a666481b0e070c18a63f884b09ad3be08d7de5bc00d7e270541e4")
file(GLOB_RECURSE OMAY_PIN_FILES
    "${OMAY_DIR}/src/*.c"
    "${OMAY_DIR}/src/*.h"
    "${OMAY_DIR}/include/*.h"
    "${OMAY_DIR}/assets/generated/*.c"
    "${OMAY_DIR}/assets/generated/*.h"
)
list(APPEND OMAY_PIN_FILES
    "${OMAY_DIR}/config/lv_conf.h"
    "${OMAY_DIR}/platform/esp32/oma_ui_component.cmake"
)
list(SORT OMAY_PIN_FILES)
set(OMAY_CONTENT_MATERIAL "")
foreach(OMAY_PIN_FILE IN LISTS OMAY_PIN_FILES)
    file(SHA256 "${OMAY_PIN_FILE}" OMAY_PIN_FILE_SHA256)
    string(APPEND OMAY_CONTENT_MATERIAL "${OMAY_PIN_FILE_SHA256}")
endforeach()
string(SHA256 OMAY_CONTENT_SHA256 "${OMAY_CONTENT_MATERIAL}")
if(NOT OMAY_CONTENT_SHA256 STREQUAL OMAY_EXPECTED_CONTENT_SHA256)
    message(FATAL_ERROR
        "Omay content mismatch: expected ${OMAY_EXPECTED_CONTENT_SHA256}, got ${OMAY_CONTENT_SHA256}")
endif()

idf_component_register(
    SRCS "oma_ui_key_map.c" "oma_ui_platform.c" "oma_ui_startup_gate.c"
         ${OMAY_COMPONENT_SOURCES}
    INCLUDE_DIRS "include" ${OMAY_PUBLIC_INCLUDE_DIRS}
    PRIV_INCLUDE_DIRS ${OMAY_PRIVATE_INCLUDE_DIRS}
    REQUIRES esp_timer lvgl oma_board
)

if(NOT CMAKE_SCRIPT_MODE_FILE)
    target_compile_definitions(
        ${COMPONENT_LIB}
        PUBLIC LV_CONF_PATH="${OMAY_LV_CONF_PATH}"
    )
endif()