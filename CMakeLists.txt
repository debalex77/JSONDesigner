cmake_minimum_required(VERSION 3.21)

project(JSONDesigner
    VERSION 0.1.0
    DESCRIPTION "JSON Spreadsheet Document Designer"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

option(JSONDESIGNER_BUILD_APP
    "Build standalone designer" ${PROJECT_IS_TOP_LEVEL})

option(JSONDESIGNER_BUILD_TESTS
    "Build tests" OFF)

set(jsondesigner_qt_components Core Gui Widgets PrintSupport LinguistTools)
if(JSONDESIGNER_BUILD_TESTS)
    list(APPEND jsondesigner_qt_components Test)
endif()

if(PROJECT_IS_TOP_LEVEL)
    if(NOT DEFINED CMAKE_CXX_COMPILER_LAUNCHER)
        find_program(CCACHE_EXECUTABLE ccache REQUIRED)
        set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_EXECUTABLE}")
    endif()
    find_package(Qt6 6.9.3 EXACT REQUIRED COMPONENTS ${jsondesigner_qt_components})
else()
    find_package(Qt6 REQUIRED COMPONENTS ${jsondesigner_qt_components})
endif()

add_subdirectory(src)

if(JSONDESIGNER_BUILD_APP)
    add_subdirectory(app)
endif()

if(JSONDESIGNER_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
