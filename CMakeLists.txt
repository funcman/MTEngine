cmake_minimum_required(VERSION 3.24)
project(MTEngine LANGUAGES CXX)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/lib")

option(MTENGINE_BUILD_EDITOR "Build the MTEngine editor" ON)
option(MTENGINE_BUILD_ZMQ "Build the bundled ZeroMQ static library" "${MTENGINE_BUILD_EDITOR}")
option(MTENGINE_BUILD_CAPNP "Build the bundled Cap'n Proto static libraries" "${MTENGINE_BUILD_EDITOR}")
option(MTENGINE_BUILD_SPROTO "Build the bundled sproto static library" "${MTENGINE_BUILD_EDITOR}")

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

if(MTENGINE_BUILD_CAPNP)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/3rd/capnproto/CMakeLists.txt")
        message(FATAL_ERROR "Missing 3rd/capnproto/CMakeLists.txt. Run git submodule update --init --recursive.")
    endif()

    function(addCapnProto)
        # Static libs with minimal dependencies; tests stay off in nested builds anyway.
        set(BUILD_SHARED_LIBS    OFF)
        set(BUILD_TESTING        OFF)
        set(WITH_OPENSSL         OFF)
        set(WITH_ZLIB            OFF)
        add_subdirectory(3rd/capnproto)
    endfunction()
    addCapnProto()
endif()

if(MTENGINE_BUILD_SPROTO)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/3rd/sproto/sproto.c")
        message(FATAL_ERROR "Missing 3rd/sproto/sproto.c. Run git submodule update --init --recursive.")
    endif()

    add_subdirectory(cmake/sproto)
    add_subdirectory(src/tools/sprotoc)
endif()

if(MTENGINE_BUILD_EDITOR)
    add_subdirectory(src/editor)
endif()

add_subdirectory(src/player)
