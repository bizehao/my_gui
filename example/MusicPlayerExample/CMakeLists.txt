set_source_files_properties("${EXAMPLE_RESOURCE}" PROPERTIES LANGUAGE RC)

add_custom_test(MusicPlayerExample WIN32
    MusicPlayer.cpp
    MusicAudio.cpp
    SystemAudio.cpp
    MusicSpectrum.cpp
    "${EXAMPLE_RESOURCE}")
target_link_libraries(MusicPlayerExample PRIVATE shlwapi)

add_test(NAME MusicPlayerExampleSmoke COMMAND MusicPlayerExample --verify)
set_tests_properties(MusicPlayerExampleSmoke PROPERTIES TIMEOUT 20)
