# Neutral Omay source-list fragment.
# The firmware-owned component wrapper may include this file and consume the
# exported lists; this file deliberately does not call idf_component_register.

get_filename_component(OMAY_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

set(OMAY_COMPONENT_SOURCES
    "${OMAY_ROOT}/src/oma_ui.c"
    "${OMAY_ROOT}/src/oma_ui_components.c"
    "${OMAY_ROOT}/src/oma_ui_theme.c"
    "${OMAY_ROOT}/src/screens/oma_screen_error.c"
    "${OMAY_ROOT}/src/screens/oma_screen_home.c"
    "${OMAY_ROOT}/src/screens/oma_screen_incoming.c"
    "${OMAY_ROOT}/src/screens/oma_screen_outgoing.c"
    "${OMAY_ROOT}/src/screens/oma_screen_peer_select.c"
    "${OMAY_ROOT}/src/screens/oma_screen_result.c"
    "${OMAY_ROOT}/src/screens/oma_screen_world_event.c"
)

get_property(OMAY_CMAKE_ROLE GLOBAL PROPERTY CMAKE_ROLE)
if(OMAY_CMAKE_ROLE STREQUAL "SCRIPT" OR
   OMAY_CMAKE_ROLE STREQUAL "FIND_PACKAGE")
    file(GLOB OMAY_GENERATED_ASSET_SOURCES
        "${OMAY_ROOT}/assets/generated/*.c"
    )
else()
    file(GLOB OMAY_GENERATED_ASSET_SOURCES CONFIGURE_DEPENDS
        "${OMAY_ROOT}/assets/generated/*.c"
    )
endif()
list(APPEND OMAY_COMPONENT_SOURCES ${OMAY_GENERATED_ASSET_SOURCES})

set(OMAY_PUBLIC_INCLUDE_DIRS
    "${OMAY_ROOT}/include"
    "${OMAY_ROOT}/assets/generated"
)

set(OMAY_PRIVATE_INCLUDE_DIRS
    "${OMAY_ROOT}/src"
)

set(OMAY_LV_CONF_PATH "${OMAY_ROOT}/config/lv_conf.h")
