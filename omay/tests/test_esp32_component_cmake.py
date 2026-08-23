from pathlib import Path

OMAY = Path(__file__).resolve().parents[1]
FRAGMENT = OMAY / "platform" / "esp32" / "oma_ui_component.cmake"


def test_component_source_glob_is_safe_in_non_project_cmake_roles():
    text = FRAGMENT.read_text()
    assert "get_property(OMAY_CMAKE_ROLE GLOBAL PROPERTY CMAKE_ROLE)" in text
    assert 'OMAY_CMAKE_ROLE STREQUAL "SCRIPT"' in text
    assert 'OMAY_CMAKE_ROLE STREQUAL "FIND_PACKAGE"' in text
    assert text.index('OMAY_CMAKE_ROLE STREQUAL "SCRIPT"') < text.index(
        "CONFIGURE_DEPENDS"
    )
    assert text.count("CONFIGURE_DEPENDS") == 1
