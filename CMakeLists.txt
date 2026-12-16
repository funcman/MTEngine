cmake_minimum_required(VERSION 3.24)
project(MTEngine LANGUAGES CXX)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/lib")

option(MTENGINE_BUILD_EDITOR "Build the MTEngine editor" ON)
option(MTENGINE_BUILD_ZMQ "Build the bundled ZeroMQ static library" "${MTENGINE_BUILD_EDITOR}")

if(MTENGINE_BUILD_ZMQ)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/3rd/libzmq/CMakeLists.txt")
        message(FATAL_ERROR "Missing 3rd/libzmq/CMakeLists.txt. Run git submodule update --init --recursive.")
    endif()

    function(addZeroMQ)
        # libzmq 4.3.5 声明的 CMake 策略版本早于 CMake 4 的兼容下限。
        set(CMAKE_POLICY_VERSION_MINIMUM 3.13)
        set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
        set(BUILD_SHARED OFF)
        set(BUILD_STATIC ON)
        set(BUILD_TESTS OFF)
        set(ENABLE_DRAFTS OFF)
        set(ENABLE_CPACK OFF)
        set(WITH_DOC OFF)
        set(WITH_DOCS OFF)
        add_subdirectory(3rd/libzmq)
    endfunction()
    addZeroMQ()
endif()

if(MTENGINE_BUILD_EDITOR)
    add_subdirectory(src/editor)
endif()

add_subdirectory(src/player)
