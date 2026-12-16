cmake_minimum_required(VERSION 3.24)
project(MTEngine LANGUAGES CXX)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/lib")

option(MTENGINE_BUILD_EDITOR "Build the MTEngine editor" ON)
if(MTENGINE_BUILD_EDITOR)
    add_subdirectory(src/editor)
endif()

add_subdirectory(src/player)
