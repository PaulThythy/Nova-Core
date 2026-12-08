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
    endif()

    if(NOVA_CORE_IPO_SUPPORTED)
        set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
        set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION_DIST TRUE)
        set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION_MINSIZEREL TRUE)
    endif()
endfunction()

# Executables → Bin/<Config>/ when NOVA_BIN_DIR is set (standalone or monorepo).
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