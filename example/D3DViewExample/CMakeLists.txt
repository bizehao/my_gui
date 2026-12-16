set_source_files_properties("${EXAMPLE_RESOURCE}" PROPERTIES LANGUAGE RC)

add_custom_test(D3DViewExample WIN32
    ShaderLab.cpp
    Verify.cpp
    "${EXAMPLE_RESOURCE}")

add_test(NAME D3DViewExampleSmoke COMMAND D3DViewExample --verify)
set_tests_properties(D3DViewExampleSmoke PROPERTIES TIMEOUT 20)
