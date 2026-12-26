## NOVA-CORE ##

cmake_minimum_required(VERSION 3.22)

# Standalone submodule checkout vs part of the Nova monorepo.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(NOVA_CORE_IS_TOP_LEVEL ON)

    set(CMAKE_CONFIGURATION_TYPES "Debug;Release;RelWithDebInfo;MinSizeRel;Dist" CACHE STRING "Build configurations" FORCE)
    set_property(CACHE CMAKE_CONFIGURATION_TYPES PROPERTY STRINGS "Debug;Release;RelWithDebInfo;MinSizeRel;Dist")

    project(Nova-Core LANGUAGES CXX)

    set(CMAKE_CXX_STANDARD 23)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)

    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Debug CACHE STRING "Choose the type of build." FORCE)
        set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "RelWithDebInfo" "MinSizeRel" "Dist")
    endif()

    # Dist mirrors Release flags (optimizations + NDEBUG). Must be set after project().
    foreach(_nova_lang C CXX)
        if(NOT CMAKE_${_nova_lang}_FLAGS_DIST)
            set(CMAKE_${_nova_lang}_FLAGS_DIST "${CMAKE_${_nova_lang}_FLAGS_RELEASE}"
                CACHE STRING "Flags used by the ${_nova_lang} compiler during Dist builds." FORCE)
        endif()
    endforeach()
    foreach(_nova_linker EXE SHARED STATIC MODULE)
        if(NOT CMAKE_${_nova_linker}_LINKER_FLAGS_DIST)
            set(CMAKE_${_nova_linker}_LINKER_FLAGS_DIST "${CMAKE_${_nova_linker}_LINKER_FLAGS_RELEASE}"
                CACHE STRING "Flags used by the linker during Dist ${_nova_linker} builds." FORCE)
        endif()
    endforeach()

    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
    set_property(GLOBAL PROPERTY USE_FOLDERS ON)

else()
    set(NOVA_CORE_IS_TOP_LEVEL OFF)
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/NovaCoreOptions.cmake")

if(NOVA_CORE_IS_TOP_LEVEL AND NOT NOVA_BIN_DIR)
    set(NOVA_BIN_DIR "${PROJECT_SOURCE_DIR}/Bin/${NOVA_TARGET_ID}")
endif()

option(NOVA_CORE_BUILD_TESTS "Build Nova-Core unit tests (doctest)" OFF)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)
file(GLOB_RECURSE HEADERS CONFIGURE_DEPENDS include/*.h include/*.hpp src/*.h)

if(BUILD_SHARED_LIBS)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

add_library(Nova-Core)

target_sources(Nova-Core PRIVATE ${SOURCES} ${HEADERS})

# Match VS filters to directory structure on disk
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${SOURCES} ${HEADERS})

# Vulkan (system dependency required by vendors and Nova-Core)
find_package(Vulkan REQUIRED)
target_include_directories(Nova-Core PUBLIC ${Vulkan_INCLUDE_DIRS})

# Third-party libraries
add_subdirectory(vendors)

# linking (volk charge le loader Vulkan dynamiquement — ne pas lier Vulkan::Vulkan)
# PUBLIC: types exposed by Nova-Core headers. PRIVATE: implementation details only.
target_link_libraries(Nova-Core
    PUBLIC
        volk
        SDL3::SDL3
        glm::glm
        imgui
        EnTT::EnTT
        TracyClient
    PRIVATE
        imguizmo
        slang
        VulkanMemoryAllocator
        assimp
        stb
        yaml-cpp::yaml-cpp
)

target_include_directories(Nova-Core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if(BUILD_SHARED_LIBS)
    set_target_properties(Nova-Core PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

# Platform + build-type macros live here (not in the monorepo root) so Core is autonomous.
nova_core_apply_build_definitions(Nova-Core)
if(NOVA_CORE_IS_TOP_LEVEL)
    nova_core_apply_optimization_options(Nova-Core)
endif()

target_compile_definitions(Nova-Core
    PUBLIC
        $<$<BOOL:${BUILD_SHARED_LIBS}>:NOVA_BUILD_SHARED>
    PRIVATE
        $<$<BOOL:${BUILD_SHARED_LIBS}>:NOVA_CORE_EXPORTS>
)

# Asset packs built by the editor only open in runtimes compiled with the same key.
set(NOVA_ASSET_PACK_KEY "0x9E3779B97F4A7C15" CACHE STRING "64-bit hex key used to obfuscate asset packs (.npack)")

target_compile_definitions(Nova-Core
    PRIVATE
        NOVA_CORE_ROOT_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}\"
        NOVA_ASSET_PACK_KEY=${NOVA_ASSET_PACK_KEY}ull
    PUBLIC
        $<$<CONFIG:Debug>:NOVA_ENABLE_ASSERTS>
)

# Unit tests (doctest vendor is pulled in only when this or NOVA_BUILD_TESTS is ON).
if(NOVA_CORE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()