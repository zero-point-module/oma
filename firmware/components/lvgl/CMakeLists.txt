if(NOT DEFINED LVGL_DIR AND DEFINED ENV{LVGL_DIR})
    set(LVGL_DIR "$ENV{LVGL_DIR}")
endif()
if(NOT DEFINED OMAY_DIR AND DEFINED ENV{OMAY_DIR})
    set(OMAY_DIR "$ENV{OMAY_DIR}")
endif()
if(NOT EXISTS "${LVGL_DIR}/env_support/cmake/esp.cmake")
    message(FATAL_ERROR "LVGL_DIR must point to pinned LVGL 9.5.0: ${LVGL_DIR}")
endif()
if(NOT EXISTS "${OMAY_DIR}/config/lv_conf.h")
    message(FATAL_ERROR "OMAY_DIR must contain the shared lv_conf.h: ${OMAY_DIR}")
endif()

set(LVGL_EXPECTED_COMMIT "85aa60d18b3d5e5588d7b247abf90198f07c8a63")
find_program(OMA_GIT_EXECUTABLE git REQUIRED)
execute_process(
    COMMAND "${OMA_GIT_EXECUTABLE}" -C "${LVGL_DIR}" rev-parse HEAD
    OUTPUT_VARIABLE LVGL_ACTUAL_COMMIT
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE LVGL_GIT_RESULT
)
if(NOT LVGL_GIT_RESULT EQUAL 0 OR NOT LVGL_ACTUAL_COMMIT STREQUAL LVGL_EXPECTED_COMMIT)
    message(FATAL_ERROR
        "LVGL revision mismatch: expected ${LVGL_EXPECTED_COMMIT}, got ${LVGL_ACTUAL_COMMIT}")
endif()
execute_process(
    COMMAND "${OMA_GIT_EXECUTABLE}" -C "${LVGL_DIR}" status --porcelain
    OUTPUT_VARIABLE LVGL_GIT_STATUS
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE LVGL_STATUS_RESULT
)
if(NOT LVGL_STATUS_RESULT EQUAL 0 OR NOT LVGL_GIT_STATUS STREQUAL "")
    message(FATAL_ERROR "LVGL checkout must be clean")
endif()

set(LVGL_ROOT_DIR "${LVGL_DIR}")
include("${LVGL_DIR}/env_support/cmake/esp.cmake")

if(NOT CMAKE_SCRIPT_MODE_FILE)
    target_compile_definitions(
        ${COMPONENT_LIB}
        PUBLIC LV_CONF_PATH="${OMAY_DIR}/config/lv_conf.h"
    )
endif()