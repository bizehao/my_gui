set_source_files_properties("${EXAMPLE_RESOURCE}" PROPERTIES LANGUAGE RC)

add_custom_test(GalleryExample WIN32 Gallery.cpp "${EXAMPLE_RESOURCE}")
