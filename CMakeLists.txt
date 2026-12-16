cmake_minimum_required(VERSION 3.24)
project(MTEngine LANGUAGES CXX)

find_package(Qt6 6.8.5 EXACT REQUIRED COMPONENTS Widgets)

foreach(dependency IN ITEMS Qt-Advanced-Docking-System mgfx JoltPhysics/Build)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/3rd/${dependency}/CMakeLists.txt")
        message(FATAL_ERROR "Missing 3rd/${dependency}/CMakeLists.txt. Run git submodule update --init --recursive.")
    endif()
endforeach()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/lib")

set(BUILD_EXAMPLES OFF)
set(BUILD_STATIC ON)
add_subdirectory(3rd/Qt-Advanced-Docking-System EXCLUDE_FROM_ALL)
if(WIN32 AND NOT MGFX_DXC_PATH AND NOT DEFINED ENV{MGFX_DXC_PATH} AND NOT DEFINED ENV{DXC_PATH}
   AND EXISTS "$ENV{VULKAN_SDK}/Bin/dxc.exe")
    set(MGFX_DXC_PATH "$ENV{VULKAN_SDK}/Bin/dxc.exe")
endif()
add_subdirectory(3rd/mgfx EXCLUDE_FROM_ALL)
set_target_properties(mgfx PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_ARCHIVE_OUTPUT_DIRECTORY}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
)

function(addJoltPhysics)
    set(JPH_BUILD_SHARED_LIBS OFF)
    set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF)
    set(JPH_USE_DX12 OFF)
    set(JPH_USE_VK OFF)
    set(JPH_USE_MTL OFF)
    add_subdirectory(3rd/JoltPhysics/Build EXCLUDE_FROM_ALL)
endfunction()
addJoltPhysics()

set(viewport_shader_dir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/viewport-shaders")
get_directory_property(viewport_platform DIRECTORY 3rd/mgfx DEFINITION MGFX_MUSH_PLATFORM)
get_directory_property(viewport_dxc_args DIRECTORY 3rd/mgfx DEFINITION MGFX_MUSH_DXC_ARG)
foreach(shader IN ITEMS viewport gizmo)
    set(shader_source "${CMAKE_CURRENT_SOURCE_DIR}/assets/shaders/${shader}.shader")
    set(shader_map "${viewport_shader_dir}/bin/${shader}.shader.map")
    add_custom_command(
        OUTPUT "${shader_map}"
        COMMAND mgfx_mush_shaderc "${shader_source}" --platform "${viewport_platform}"
                --out "${viewport_shader_dir}" ${viewport_dxc_args}
        DEPENDS mgfx_mush_shaderc "${shader_source}"
        VERBATIM
    )
    list(APPEND viewport_shader_maps "${shader_map}")
endforeach()
add_custom_target(mtengine_viewport_shader DEPENDS ${viewport_shader_maps})

qt_add_executable(MTEngine src/main.cpp src/viewport.cpp src/viewport_widget.cpp)
add_dependencies(MTEngine mtengine_viewport_shader Jolt)
target_compile_features(MTEngine PRIVATE cxx_std_17)
target_compile_options(MTEngine PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_link_libraries(MTEngine PRIVATE Qt6::Widgets ads::qtadvanceddocking mgfx)
