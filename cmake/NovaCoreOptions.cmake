# Platform / build-type compile definitions owned by Nova-Core.
# Safe to include from the Nova monorepo root (include_guard).

include_guard(GLOBAL)

include(CheckIPOSupported)
check_ipo_supported(RESULT NOVA_CORE_IPO_SUPPORTED OUTPUT NOVA_CORE_IPO_ERROR)

# ---------------------------------------------------------------------------
# Platform macros (PUBLIC on Nova-Core so Platform.h / EntryPoint.h see them)
# ---------------------------------------------------------------------------
if(WIN32)
    set(NOVA_CORE_PLATFORM_DEFINE NOVA_WINDOWS)
elseif(APPLE)
    set(NOVA_CORE_PLATFORM_DEFINE NOVA_MACOS)
elseif(UNIX)
    set(NOVA_CORE_PLATFORM_DEFINE NOVA_LINUX)
else()
    set(NOVA_CORE_PLATFORM_DEFINE NOVA_UNKNOWN_PLATFORM)
endif()

# Back-compat name used by the Nova monorepo helpers.
if(NOT DEFINED NOVA_PLATFORM_DEFINE)
    set(NOVA_PLATFORM_DEFINE "${NOVA_CORE_PLATFORM_DEFINE}")
endif()

# Target identity used in output folders: Bin/<Platform>-<Arch>/<Config>/
if(WIN32)
    set(NOVA_TARGET_PLATFORM "Windows")
elseif(APPLE)
    set(NOVA_TARGET_PLATFORM "macOS")
elseif(UNIX)
    set(NOVA_TARGET_PLATFORM "Linux")
else()
    set(NOVA_TARGET_PLATFORM "Unknown")
endif()

string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _nova_processor)
if(_nova_processor MATCHES "^(amd64|x86_64|x64)$")
    set(NOVA_TARGET_ARCH "x86_64")
elseif(_nova_processor MATCHES "^(i[3-6]86|x86)$")
    set(NOVA_TARGET_ARCH "x86")
elseif(_nova_processor MATCHES "^(arm64|aarch64)$")
    set(NOVA_TARGET_ARCH "ARM64")
elseif(CMAKE_SYSTEM_PROCESSOR)
    set(NOVA_TARGET_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
else()
    set(NOVA_TARGET_ARCH "Unknown")
endif()
unset(_nova_processor)

set(NOVA_TARGET_ID "${NOVA_TARGET_PLATFORM}-${NOVA_TARGET_ARCH}")
message(STATUS "Nova target: ${NOVA_TARGET_ID}")

function(nova_core_apply_build_definitions target)
    target_compile_definitions(${target}
        PUBLIC
            ${NOVA_CORE_PLATFORM_DEFINE}
            $<$<CONFIG:Debug>:NOVA_DEBUG>
            $<$<CONFIG:Release>:NOVA_RELEASE>
            $<$<CONFIG:RelWithDebInfo>:NOVA_RELWITHDEBINFO>
            $<$<CONFIG:MinSizeRel>:NOVA_MINSIZEREL>
            $<$<CONFIG:Dist>:NOVA_DIST>
    )
endfunction()

function(nova_core_apply_optimization_options target)
    if(MSVC)
        target_compile_options(${target}
            PRIVATE
                $<$<CONFIG:Release>:/O2>
                $<$<CONFIG:Release>:/Ob2>
                $<$<CONFIG:Release>:/Ot>
                $<$<CONFIG:Dist>:/O2>
                $<$<CONFIG:Dist>:/Ob2>
                $<$<CONFIG:Dist>:/Ot>
                $<$<CONFIG:RelWithDebInfo>:/O2>
                $<$<CONFIG:RelWithDebInfo>:/Ob2>
                $<$<CONFIG:MinSizeRel>:/O1>
                $<$<CONFIG:MinSizeRel>:/Ob1>
                $<$<CONFIG:Release>:/GL>
                $<$<CONFIG:Dist>:/GL>
                $<$<CONFIG:MinSizeRel>:/GL>
        )
        target_link_options(${target}
            PRIVATE
                $<$<CONFIG:Release>:/LTCG>
                $<$<CONFIG:Dist>:/LTCG>
                $<$<CONFIG:MinSizeRel>:/LTCG>
        )
    else()
        target_compile_options(${target}
            PRIVATE
                $<$<CONFIG:Release>:-O3>
                $<$<CONFIG:Dist>:-O3>
                $<$<CONFIG:RelWithDebInfo>:-O2>
                $<$<CONFIG:MinSizeRel>:-Os>
        )
        # GCC PR106103: LTO + -Os ICEs on MinGW (binds_to_current_def_p).
        # -fno-declone-ctor-dtor is the documented workaround; keep -Os and LTO.
        # MinSizeRel compiles with -Os and Nova uses LTO for this config. The combination causes the crash on GCC 15.2
        if(MINGW)
            target_compile_options(${target}
                PRIVATE
                    $<$<CONFIG:MinSizeRel>:-fno-declone-ctor-dtor>
            )
            target_link_options(${target}
                PRIVATE
                    $<$<CONFIG:MinSizeRel>:-fno-declone-ctor-dtor>
            )
        endif()
    endif()

    if(NOVA_CORE_IPO_SUPPORTED)
        set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
        set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION_DIST TRUE)
        set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION_MINSIZEREL TRUE)
    endif()
endfunction()

# Executables → Bin/<Platform>-<Arch>/<Config>/ when NOVA_BIN_DIR is set.
function(nova_core_set_runtime_output target)
    if(NOT NOVA_BIN_DIR)
        return()
    endif()
    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${NOVA_BIN_DIR}/$<CONFIG>"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${NOVA_BIN_DIR}/Debug"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${NOVA_BIN_DIR}/Release"
        RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${NOVA_BIN_DIR}/RelWithDebInfo"
        RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${NOVA_BIN_DIR}/MinSizeRel"
        RUNTIME_OUTPUT_DIRECTORY_DIST "${NOVA_BIN_DIR}/Dist"
        VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/"
    )
endfunction()

function(nova_core_configure_target target)
    nova_core_apply_build_definitions(${target})
    nova_core_apply_optimization_options(${target})
endfunction()