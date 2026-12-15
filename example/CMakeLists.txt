set(HADAL_FONT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../yoga-layout-report/_shared/fonts")
configure_file(HadalFonts.rc.in HadalFonts.rc @ONLY)

add_custom_test(HadalExample WIN32
    Hadal.cpp
    HadalVisuals.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/HadalFonts.rc"
    "${CMAKE_CURRENT_SOURCE_DIR}/../res/Resource.rct")

add_test(NAME HadalExampleSmoke COMMAND HadalExample --verify)
set_tests_properties(HadalExampleSmoke PROPERTIES TIMEOUT 20)
