add_executable(JSONDesignerApp ../main.cpp)
target_link_libraries(JSONDesignerApp PRIVATE JSONDesignerWidgets)
qt6_add_resources(JSONDesignerApp samples PREFIX "/" BASE "../examples" FILES "../examples/invoice.json")
qt6_add_resources(JSONDesignerApp branding PREFIX "/branding" FILES "jsondesigner.svg")

if(WIN32)
    enable_language(RC)
    configure_file(jsondesigner.rc.in jsondesigner.rc @ONLY)
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/jsondesigner.rc" PROPERTIES
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/jsondesigner.ico")
    target_sources(JSONDesignerApp PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/jsondesigner.rc")
endif()
