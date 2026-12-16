set_source_files_properties("${EXAMPLE_RESOURCE}" PROPERTIES LANGUAGE RC)
set(HADAL_FONT_DIR "${PROJECT_SOURCE_DIR}/yoga-layout-report/_shared/fonts")
configure_file(HadalFonts.rc.in HadalFonts.rc @ONLY)

add_custom_test(HadalExample WIN32
    Hadal.cpp
    HadalVisuals.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/HadalFonts.rc"
    "${EXAMPLE_RESOURCE}")

add_test(NAME HadalExampleSmoke COMMAND HadalExample --verify)
set_tests_properties(HadalExampleSmoke PROPERTIES TIMEOUT 20)
