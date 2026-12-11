cmake_minimum_required(VERSION 3.24)
project(MTEngine LANGUAGES CXX)

find_package(Qt6 6.8.5 EXACT REQUIRED COMPONENTS Widgets)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/3rd/Qt-Advanced-Docking-System/CMakeLists.txt")
    message(FATAL_ERROR "Initialize the ADS submodule with git submodule update --init --recursive.")
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/lib")

set(BUILD_EXAMPLES OFF)
set(BUILD_STATIC ON)
add_subdirectory(3rd/Qt-Advanced-Docking-System EXCLUDE_FROM_ALL)

qt_add_executable(MTEngine src/main.cpp)
target_compile_features(MTEngine PRIVATE cxx_std_17)
target_link_libraries(MTEngine PRIVATE Qt6::Widgets ads::qtadvanceddocking)
