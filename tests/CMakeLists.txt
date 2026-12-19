add_executable(report_test report_test.cpp)
target_link_libraries(report_test PRIVATE JSONDesignerWidgets Qt6::Test)
add_test(NAME invoice COMMAND report_test)
set_tests_properties(invoice PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
