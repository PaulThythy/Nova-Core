## NOVA-CORE TESTS ##
# Unit tests for Nova-Core (doctest). Enabled with -DNOVA_CORE_BUILD_TESTS=ON

file(GLOB_RECURSE NOVA_CORE_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
)
file(GLOB_RECURSE NOVA_CORE_TEST_HEADERS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
)

add_executable(Nova-Core-Tests ${NOVA_CORE_TEST_SOURCES} ${NOVA_CORE_TEST_HEADERS})

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${NOVA_CORE_TEST_SOURCES} ${NOVA_CORE_TEST_HEADERS})

# doctest_with_main provides the test runner (compiles the doctest static lib).
target_link_libraries(Nova-Core-Tests PRIVATE Nova-Core doctest::doctest_with_main)
target_include_directories(Nova-Core-Tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

set_target_properties(Nova-Core-Tests PROPERTIES FOLDER "Tests")

# Build defs come from Core; runtime output / opts depend on standalone vs monorepo.
nova_core_apply_build_definitions(Nova-Core-Tests)
if(NOVA_CORE_IS_TOP_LEVEL)
    nova_core_apply_optimization_options(Nova-Core-Tests)
    nova_core_set_runtime_output(Nova-Core-Tests)
else()
    nova_apply_optimization_options(Nova-Core-Tests)
    nova_set_runtime_output(Nova-Core-Tests)
endif()

include("${DOCTEST_CMAKE_HELPER}")
doctest_discover_tests(Nova-Core-Tests)
