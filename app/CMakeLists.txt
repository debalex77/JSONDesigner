add_executable(JSONDesignerApp ../main.cpp)
target_link_libraries(JSONDesignerApp PRIVATE JSONDesignerWidgets)
qt6_add_resources(JSONDesignerApp samples PREFIX "/" BASE "../examples" FILES "../examples/invoice.json")
