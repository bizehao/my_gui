set_source_files_properties("${EXAMPLE_RESOURCE}" PROPERTIES LANGUAGE RC)

add_custom_test(GalleryExample WIN32 Gallery.cpp "${EXAMPLE_RESOURCE}")

# 主题资源：拷到 exe 同级的 res/Theme/ 下，Window 初始化时按这个路径挂热重载。
# 用独立 target 而不是 POST_BUILD：改 .xml 不触发重链接，POST_BUILD 不会跑。
add_custom_target(GalleryThemeAssets ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:GalleryExample>/res/Theme"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${PROJECT_SOURCE_DIR}/res/Theme/Fluent.xml"
            "$<TARGET_FILE_DIR:GalleryExample>/res/Theme/Fluent.xml"
    DEPENDS "${PROJECT_SOURCE_DIR}/res/Theme/Fluent.xml"
    VERBATIM)
add_dependencies(GalleryExample GalleryThemeAssets)
