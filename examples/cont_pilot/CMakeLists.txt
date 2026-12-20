cmake_minimum_required(VERSION 3.21)
project(JSONDesignerContPilot LANGUAGES CXX)

find_package(Qt6 6.9.3 EXACT REQUIRED COMPONENTS Widgets)
add_subdirectory(../.. jsondesigner)

add_executable(cont_invoice_pilot main.cpp)
target_link_libraries(cont_invoice_pilot PRIVATE JSONDesignerWidgets Qt6::Widgets)
if(MSVC)
    target_compile_options(cont_invoice_pilot PRIVATE /utf-8)
endif()

foreach(template title.json table.json)
    configure_file(${template} ${template} COPYONLY)
endforeach()
