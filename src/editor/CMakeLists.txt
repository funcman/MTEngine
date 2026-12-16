find_package(Qt6 6.8.5 EXACT REQUIRED COMPONENTS Widgets)

set(thirdPartyDir "${PROJECT_SOURCE_DIR}/3rd")
set(thirdPartyBuildDir "${PROJECT_BINARY_DIR}/3rd")
foreach(dependency IN ITEMS Qt-Advanced-Docking-System mgfx JoltPhysics/Build)
    if(NOT EXISTS "${thirdPartyDir}/${dependency}/CMakeLists.txt")
        message(FATAL_ERROR "Missing 3rd/${dependency}/CMakeLists.txt. Run git submodule update --init --recursive.")
    endif()
endforeach()

set(BUILD_EXAMPLES OFF)
set(BUILD_STATIC ON)
add_subdirectory("${thirdPartyDir}/Qt-Advanced-Docking-System" "${thirdPartyBuildDir}/Qt-Advanced-Docking-System" EXCLUDE_FROM_ALL)

include("${PROJECT_SOURCE_DIR}/cmake/FindEditorDxc.cmake")

function(addMgfx)
    # mgfx 首次创建缓存项时，保留上层选定的 DXC 路径。
    set(CMAKE_POLICY_DEFAULT_CMP0126 NEW)
    findEditorDxc(MGFX_DXC_PATH)
    add_subdirectory("${thirdPartyDir}/mgfx" "${thirdPartyBuildDir}/mgfx" EXCLUDE_FROM_ALL)
endfunction()
addMgfx()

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
    add_subdirectory("${thirdPartyDir}/JoltPhysics/Build" "${thirdPartyBuildDir}/JoltPhysics/Build" EXCLUDE_FROM_ALL)
endfunction()
addJoltPhysics()

set(viewportShaderDir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/viewport-shaders")
get_directory_property(viewportPlatform DIRECTORY "${thirdPartyDir}/mgfx" DEFINITION MGFX_MUSH_PLATFORM)
get_directory_property(viewportDxcArgs DIRECTORY "${thirdPartyDir}/mgfx" DEFINITION MGFX_MUSH_DXC_ARG)
foreach(shader IN ITEMS viewport gizmo)
    set(shaderSource "${PROJECT_SOURCE_DIR}/assets/shaders/${shader}.shader")
    set(shaderMap "${viewportShaderDir}/bin/${shader}.shader.map")
    add_custom_command(
        OUTPUT "${shaderMap}"
        COMMAND mgfx_mush_shaderc "${shaderSource}" --platform "${viewportPlatform}"
                --out "${viewportShaderDir}" ${viewportDxcArgs}
        DEPENDS mgfx_mush_shaderc "${shaderSource}"
        VERBATIM
    )
    list(APPEND viewportShaderMaps "${shaderMap}")
endforeach()
add_custom_target(mtengine_viewport_shader DEPENDS ${viewportShaderMaps})

qt_add_executable(MTEngine
    main.cpp
    viewport.cpp
    viewport_widget.cpp
)
add_dependencies(MTEngine mtengine_viewport_shader Jolt)
target_compile_features(MTEngine PRIVATE cxx_std_17)
target_compile_options(MTEngine PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_link_libraries(MTEngine PRIVATE Qt6::Widgets ads::qtadvanceddocking mgfx)
