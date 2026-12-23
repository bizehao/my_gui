set_source_files_properties("${EXAMPLE_RESOURCE}" PROPERTIES LANGUAGE RC)

# 与 MusicPlayerExample 共用音频 / 频谱实现，只把界面组织方式换成标记语言
add_custom_test(MusicPlayerXamlExample WIN32
    MusicPlayerXaml.cpp
    ../MusicPlayerExample/MusicAudio.cpp
    ../MusicPlayerExample/SystemAudio.cpp
    ../MusicPlayerExample/MusicSpectrum.cpp
    "${EXAMPLE_RESOURCE}")
target_include_directories(MusicPlayerXamlExample PRIVATE "../MusicPlayerExample")
target_link_libraries(MusicPlayerXamlExample PRIVATE shlwapi dbghelp)

# 界面描述文件的源码路径：开发时热重载直接读这一份，改完 XML 点「热重载」即可，
# 不必等构建拷贝（拷贝那份只在部署后 / 源码目录不存在时兜底）。
target_compile_definitions(MusicPlayerXamlExample PRIVATE
    GUI_MUSIC_XML_SOURCE=L"${CMAKE_CURRENT_SOURCE_DIR}/MusicPlayer.xml")

# 界面描述文件：拷到 exe 同级，程序用 exe 目录拼路径加载。
# 用独立 target 而不是 POST_BUILD：改 .xml 不触发重链接，POST_BUILD 不会跑，
# 会出现「改了界面但运行的是旧界面」。
add_custom_target(MusicPlayerXamlExampleAssets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/MusicPlayer.xml"
            "$<TARGET_FILE_DIR:MusicPlayerXamlExample>/MusicPlayer.xml"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/MusicPlayer.xml"
    VERBATIM)
add_dependencies(MusicPlayerXamlExample MusicPlayerXamlExampleAssets)

add_test(NAME MusicPlayerXamlExampleSmoke COMMAND MusicPlayerXamlExample --verify)
set_tests_properties(MusicPlayerXamlExampleSmoke PROPERTIES TIMEOUT 20)
