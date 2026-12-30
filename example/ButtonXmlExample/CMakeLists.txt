set_source_files_properties("${EXAMPLE_RESOURCE}" PROPERTIES LANGUAGE RC)

add_custom_test(ButtonXmlExample WIN32
    main.cpp
    "${EXAMPLE_RESOURCE}")

# 界面文件与主题 XML 拷到 exe 同级：
#   * buttons.xml：程序按 exe 目录拼路径加载
#   * res/Theme/Fluent.xml：Window 默认主题路径是 exe 目录 / res/Theme/Fluent.xml
# 用独立 target 而不是 POST_BUILD：改 XML 不应触发重链接。
add_custom_target(ButtonXmlExampleAssets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/buttons.xml"
            "$<TARGET_FILE_DIR:ButtonXmlExample>/buttons.xml"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg"
            "$<TARGET_FILE_DIR:ButtonXmlExample>/icon.svg"
    COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:ButtonXmlExample>/res/Theme"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${PROJECT_SOURCE_DIR}/res/Theme/Fluent.xml"
            "$<TARGET_FILE_DIR:ButtonXmlExample>/res/Theme/Fluent.xml"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/buttons.xml"
        "${CMAKE_CURRENT_SOURCE_DIR}/icon.svg"
        "${PROJECT_SOURCE_DIR}/res/Theme/Fluent.xml"
    VERBATIM)
add_dependencies(ButtonXmlExample ButtonXmlExampleAssets)

add_test(NAME ButtonXmlExampleSmoke COMMAND ButtonXmlExample --verify)
set_tests_properties(ButtonXmlExampleSmoke PROPERTIES TIMEOUT 20)
