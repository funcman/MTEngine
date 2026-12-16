function(checkDxcSpirv dxcPath probeBase errorVar)
    file(REMOVE "${probeBase}.spv")
    execute_process(
        COMMAND "${dxcPath}" -T ps_6_0 -E main -spirv -Fo "${probeBase}.spv" "${probeBase}.hlsl"
        RESULT_VARIABLE probeResult
        OUTPUT_VARIABLE probeOutput
        ERROR_VARIABLE probeError
        TIMEOUT 10
    )
    if(probeResult STREQUAL "0" AND EXISTS "${probeBase}.spv")
        set(${errorVar} "" PARENT_SCOPE)
    else()
        string(STRIP "${probeOutput}\n${probeError}" probeDetails)
        set(${errorVar} "SPIR-V probe failed (result: ${probeResult}). ${probeDetails}" PARENT_SCOPE)
    endif()
endfunction()

function(findEditorDxc outputVar)
    set(probeBase "${CMAKE_CURRENT_BINARY_DIR}/mtengine_dxc_probe")
    file(CONFIGURE OUTPUT "${probeBase}.hlsl" CONTENT "float4 main() : SV_Target { return 1; }\n")

    if(MGFX_DXC_PATH)
        set(explicitDxc "${MGFX_DXC_PATH}")
    elseif(NOT "$ENV{MGFX_DXC_PATH}" STREQUAL "")
        set(explicitDxc "$ENV{MGFX_DXC_PATH}")
    elseif(NOT "$ENV{DXC_PATH}" STREQUAL "")
        set(explicitDxc "$ENV{DXC_PATH}")
    endif()

    if(DEFINED explicitDxc)
        checkDxcSpirv("${explicitDxc}" "${probeBase}" probeError)
        if(probeError)
            message(FATAL_ERROR "Explicit DXC '${explicitDxc}' cannot compile SPIR-V.\n${probeError}")
        endif()
        set(${outputVar} "${explicitDxc}" PARENT_SCOPE)
        return()
    endif()

    # DXC 在构建主机上执行，交叉编译时也按主机选择可执行文件。
    set(dxcName dxc)
    set(sdkBin bin)
    if(CMAKE_HOST_WIN32)
        set(dxcName dxc.exe)
        set(sdkBin Bin)
    endif()

    set(candidates)
    if(NOT "$ENV{VULKAN_SDK}" STREQUAL "")
        list(APPEND candidates "$ENV{VULKAN_SDK}/${sdkBin}/${dxcName}")
    endif()
    cmake_path(CONVERT "$ENV{PATH}" TO_CMAKE_PATH_LIST pathDirectories NORMALIZE)
    foreach(directory IN LISTS pathDirectories)
        list(APPEND candidates "${directory}/${dxcName}")
    endforeach()

    if(CMAKE_HOST_APPLE)
        find_program(mteBrew NAMES brew HINTS /opt/homebrew/bin /usr/local/bin NO_CACHE NO_CMAKE_FIND_ROOT_PATH)
        if(mteBrew)
            execute_process(
                COMMAND "${mteBrew}" --prefix
                RESULT_VARIABLE brewResult
                OUTPUT_VARIABLE brewPrefix
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET
                TIMEOUT 5
            )
            if(brewResult STREQUAL "0" AND NOT brewPrefix STREQUAL "")
                list(APPEND candidates "${brewPrefix}/bin/${dxcName}")
            endif()
        endif()
    endif()

    find_program(mteDefaultDxc NAMES "${dxcName}" NO_CACHE NO_CMAKE_FIND_ROOT_PATH)
    if(mteDefaultDxc)
        list(APPEND candidates "${mteDefaultDxc}")
    endif()
    list(REMOVE_DUPLICATES candidates)

    set(rejectedDxc "")
    foreach(candidate IN LISTS candidates)
        if(NOT EXISTS "${candidate}" OR IS_DIRECTORY "${candidate}")
            continue()
        endif()
        checkDxcSpirv("${candidate}" "${probeBase}" probeError)
        if(NOT probeError)
            set(${outputVar} "${candidate}" PARENT_SCOPE)
            return()
        endif()
        string(APPEND rejectedDxc "\n  ${candidate}: ${probeError}")
    endforeach()

    message(FATAL_ERROR "No DXC with SPIR-V support found. Set MGFX_DXC_PATH to a compatible executable.${rejectedDxc}")
endfunction()
