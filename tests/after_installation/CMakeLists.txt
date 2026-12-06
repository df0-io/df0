cmake_minimum_required(VERSION 3.21)
project(df0_after_installation_tests LANGUAGES CXX)

# This project is designed to be built and run AFTER the DF-0 has been installed.
# It simulates how a downstream user would find and use the SDK, verifying the installation.
# It relies on a CMake toolchain file or CMAKE_PREFIX_PATH to locate the installed DF-0.
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    message(WARNING "CMAKE_TOOLCHAIN_FILE is not defined. find_package(df0) will rely on CMAKE_PREFIX_PATH to find the installed SDK.")
endif()

enable_testing()

# Verify that the DF-0 can be found in the current environment.
find_package(df0 CONFIG REQUIRED)

# --- 0. Installed public header validation --------------------------------
# Two complementary checks now guard the installed artifact:
#
#   0a. Self-containment (compile gate, builds as part of `cmake --build`).
#       Every installed public header is compiled alone, in its own
#       translation unit, via an OBJECT library. A public header that needs
#       a preceding include or a missing dependency fails the build
#       immediately. This replaces the manual "integration test happens to
#       touch this header" coverage that used to be the only guarantee.
#
#   0b. Umbrella reachability (CTest gate). Walk the quote-relative include
#       graph from df0/df0.hpp and verify that every installed public header
#       is reachable. A header that is installed but absent from the umbrella
#       is invisible to a downstream user who only includes "df0/df0.hpp".
#
# Both checks are derived from the installation itself and stay in sync as
# new headers are added. This mirrors the header hygiene gates used by Boost
# (per-header compile checks) and Qt (headersclean against installed headers).

# Locate the installed include root that holds df0/df0.hpp.
get_target_property(_df0_include_dirs df0_core INTERFACE_INCLUDE_DIRECTORIES)
set(_df0_installed_include_dir "")
if(_df0_include_dirs)
    foreach(_dir IN LISTS _df0_include_dirs)
        if(EXISTS "${_dir}/df0/df0.hpp")
            set(_df0_installed_include_dir "${_dir}")
            break()
        endif()
    endforeach()
endif()
if(NOT _df0_installed_include_dir)
    message(FATAL_ERROR
        "Could not locate the installed DF-0 include directory containing "
        "df0/df0.hpp. df0_core INTERFACE_INCLUDE_DIRECTORIES = ${_df0_include_dirs}")
endif()

file(GLOB_RECURSE _df0_installed_headers
    RELATIVE "${_df0_installed_include_dir}"
    "${_df0_installed_include_dir}/df0/*.h"
    "${_df0_installed_include_dir}/df0/*.hpp"
)
if(NOT _df0_installed_headers)
    message(FATAL_ERROR "No public headers found under ${_df0_installed_include_dir}/df0")
endif()

# --- 0a. Self-containment: one TU per installed public header ------------
set(_df0_header_check_dir "${CMAKE_BINARY_DIR}/df0_header_checks")
file(MAKE_DIRECTORY "${_df0_header_check_dir}")

set(_df0_header_check_sources "")
foreach(_hdr IN LISTS _df0_installed_headers)
    string(MAKE_C_IDENTIFIER "${_hdr}" _ident)
    set(_src "${_df0_header_check_dir}/check_${_ident}.cpp")
    file(WRITE "${_src}" "#include <${_hdr}>\n")
    list(APPEND _df0_header_check_sources "${_src}")
endforeach()

add_library(df0_public_header_checks OBJECT ${_df0_header_check_sources})
target_compile_features(df0_public_header_checks PRIVATE cxx_std_20)

# Mirror whichever sublibraries this installation actually provides so their
# INTERFACE requirements (include dirs, compile definitions, features) are
# available to the header checks. This also lets feature macros such as
# DF0_CT2 reach the feature-gated headers exactly as a consumer would see them.
set(_df0_link_targets df0_core)
foreach(_t IN ITEMS
        df0_audit
        df0_office_formats
        df0_mail
        df0_ocr
        df0_archives
        df0_fuzzy_match
        df0_base64
        df0_content_type
        df0_http
        df0_openai
        df0_xml
        df0_local_ai)
    if(TARGET ${_t})
        list(APPEND _df0_link_targets ${_t})
    endif()
endforeach()
target_link_libraries(df0_public_header_checks PRIVATE ${_df0_link_targets})

# --- 0b. Umbrella reachability (CTest gate) -----------------------------
add_test(
    NAME umbrella_reachability
    COMMAND ${CMAKE_COMMAND}
        -DDF0_INCLUDE_DIR=${_df0_installed_include_dir}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/check_umbrella.cmake
)

# --- 1. Integration Example Test ---
# This section rebuilds and tests the integration_example from scratch,
# relying on find_package(df0) to link against the installed SDK.

# First, copy the example source files into a subdirectory of our build tree.
# The source files are located relative to this script in the main 'tests' directory.
set(EXAMPLE_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)
add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/integration_test_src/CMakeLists.txt
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/integration_test_src
    COMMAND ${CMAKE_COMMAND} -E copy ${EXAMPLE_SRC_DIR}/integration_example.cmake ${CMAKE_BINARY_DIR}/integration_test_src/CMakeLists.txt
    COMMAND ${CMAKE_COMMAND} -E copy ${EXAMPLE_SRC_DIR}/integration_example.cpp ${CMAKE_BINARY_DIR}/integration_test_src/integration_example.cpp
    DEPENDS ${EXAMPLE_SRC_DIR}/integration_example.cmake ${EXAMPLE_SRC_DIR}/integration_example.cpp
    COMMENT "Setting up integration example source files"
)
add_custom_target(setup_integration_test ALL
    DEPENDS ${CMAKE_BINARY_DIR}/integration_test_src/CMakeLists.txt
)

# We must pass down the configuration that allows the sub-project to find dependencies.
# This is done by constructing a list of options to pass to the cmake command.
set(CONFIGURE_OPTIONS "")
if(DEFINED CMAKE_BUILD_TYPE AND NOT CMAKE_BUILD_TYPE STREQUAL "")
    list(APPEND CONFIGURE_OPTIONS "-DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}")
endif()
# The find_package(df0) call above located the SDK. To ensure the nested
# integration_example project can also find it, we forward any relevant
# variables that were used for the initial find_package call.
if(DEFINED CMAKE_TOOLCHAIN_FILE AND EXISTS "${CMAKE_TOOLCHAIN_FILE}")
    list(APPEND CONFIGURE_OPTIONS "-DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}")
endif()
if(DEFINED CMAKE_PREFIX_PATH)
    list(APPEND CONFIGURE_OPTIONS "-DCMAKE_PREFIX_PATH=${CMAKE_PREFIX_PATH}")
endif()
if(DEFINED VCPKG_TARGET_TRIPLET)
    list(APPEND CONFIGURE_OPTIONS "-DVCPKG_TARGET_TRIPLET=${VCPKG_TARGET_TRIPLET}")
endif()

# Test 1: Configure the integration example project
add_test(
    NAME integration_configure
    COMMAND ${CMAKE_COMMAND} ${CONFIGURE_OPTIONS}
        -S ${CMAKE_BINARY_DIR}/integration_test_src
        -B ${CMAKE_BINARY_DIR}/integration_test_build
)
set_property(TEST integration_configure PROPERTY DEPENDS setup_integration_test)

# Test 2: Build the integration example
add_test(
    NAME integration_build
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}/integration_test_build --config $<CONFIG>
)
set_property(TEST integration_build PROPERTY DEPENDS integration_configure)

# Test 3: Run the built example from its build directory
# Determine where the executable is located in the build tree.
# Multi-config generators (like Visual Studio) use subdirectories (e.g., Debug/Release).
# Single-config generators (like Make/Ninja) place executables in the root of the build dir.
get_property(is_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(is_multi_config)
    # For multi-config, the executable is in a config-specific subdirectory.
    # We use a generator expression to get the correct path at test time.
    set(integration_exe_path "${CMAKE_BINARY_DIR}/integration_test_build/$<CONFIG>/integration_example${CMAKE_EXECUTABLE_SUFFIX}")
    set(integration_working_dir "${CMAKE_BINARY_DIR}/integration_test_build/$<CONFIG>")
else()
    # For single-config, it's directly in the build directory.
    set(integration_exe_path "${CMAKE_BINARY_DIR}/integration_test_build/integration_example${CMAKE_EXECUTABLE_SUFFIX}")
    set(integration_working_dir "${CMAKE_BINARY_DIR}/integration_test_build")
endif()
add_test(
    NAME integration_run_from_build_tree
    COMMAND ${integration_exe_path} ${EXAMPLE_SRC_DIR}/data_processing_definition.doc
    WORKING_DIRECTORY ${integration_working_dir}
)
set_property(TEST integration_run_from_build_tree PROPERTY DEPENDS integration_build)

# Test 3.5: Verify the build type of the integration example executable
# We define per-configuration tests. CTest, when invoked with -C <config>,
# will automatically run the test whose CONFIGURATIONS list contains <config>.
# This works for both single- and multi-config generators.
add_test(
    NAME integration_verify_build_type_Release
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel
    COMMAND ${integration_exe_path} --check-build-type
)
set_property(TEST integration_verify_build_type_Release PROPERTY PASS_REGULAR_EXPRESSION "Build type: Release")
set_property(TEST integration_verify_build_type_Release PROPERTY DEPENDS integration_build)

add_test(
    NAME integration_verify_build_type_Debug
    CONFIGURATIONS Debug
    COMMAND ${integration_exe_path} --check-build-type
)
set_property(TEST integration_verify_build_type_Debug PROPERTY PASS_REGULAR_EXPRESSION "Build type: Debug")
set_property(TEST integration_verify_build_type_Debug PROPERTY DEPENDS integration_build)

# Test 4: Install the example (to test its install rules)
add_test(
    NAME integration_install
    COMMAND ${CMAKE_COMMAND} --install ${CMAKE_BINARY_DIR}/integration_test_build --prefix ${CMAKE_BINARY_DIR}/integration_test_install --config $<CONFIG>
)
set_property(TEST integration_install PROPERTY DEPENDS integration_run_from_build_tree)

# Test 5: Run the installed example
add_test(
    NAME integration_run_installed
    COMMAND ${CMAKE_BINARY_DIR}/integration_test_install/bin/integration_example${CMAKE_EXECUTABLE_SUFFIX} ${EXAMPLE_SRC_DIR}/data_processing_definition.doc
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/integration_test_install/bin
)
set_property(TEST integration_run_installed PROPERTY DEPENDS integration_install)


# --- 2. CLI Tests ---
# This section finds the 'df0' executable in the path
# and runs it against test files.

find_program(DF0_CLI df0 REQUIRED)
message(STATUS "Found DF-0 CLI for testing at: ${DF0_CLI}")

foreach(file IN ITEMS 1.doc 1.pdf basic_ocr-eng.png)
    add_test(
        NAME cli_${file}
        COMMAND ${DF0_CLI} ${EXAMPLE_SRC_DIR}/${file}
    )
endforeach()

# Run representative formats with the stateful audit pipeline enabled.
# This verifies that injected auditing is composable with the CLI and
# does not alter normal document processing.
set(CLI_AUDIT_TEST_FILES
    1.docx
    1.odt
    1.xlsx
    1.doc
    1.pdf
    first.eml
)

foreach(file IN LISTS CLI_AUDIT_TEST_FILES)
    add_test(
        NAME cli_verbose_${file}
        COMMAND ${DF0_CLI} --verbose ${EXAMPLE_SRC_DIR}/${file}
    )
endforeach()

# Exercise the file-based audit sink through the CLI.
add_test(
    NAME cli_verbose_with_log_file_1.docx
    COMMAND ${DF0_CLI}
        --verbose
        --log_file ${CMAKE_BINARY_DIR}/audit_cli_1.docx.json
        ${EXAMPLE_SRC_DIR}/1.docx
)

# Verify basic alternate exporter paths through the installed CLI.
add_test(
    NAME cli_html_output_1.doc
    COMMAND ${DF0_CLI} --output_type html ${EXAMPLE_SRC_DIR}/1.doc
)

add_test(
    NAME cli_metadata_output_1.doc
    COMMAND ${DF0_CLI} --output_type metadata ${EXAMPLE_SRC_DIR}/1.doc
)
