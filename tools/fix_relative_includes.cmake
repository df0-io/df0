cmake_minimum_required(VERSION 3.17)

# Fix non-file-relative #include "..." in public headers.
#
# Usage:
#   cmake -P tools/fix_relative_includes.cmake           # dry-run, prints changes
#   cmake -DAPPLY=ON -P tools/fix_relative_includes.cmake # writes changes
#
# The script scans all .h and .hpp files under src/.
# For every #include "..." directive, if the included file does NOT exist
# relative to the including header, but DOES exist relative to src/,
# it rewrites the include to a path relative to the including header.

if(NOT DEFINED SRC_DIR)
    get_filename_component(_repo_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
    set(SRC_DIR "${_repo_root}/src")
endif()

set(_apply FALSE)
if(DEFINED APPLY AND APPLY)
    set(_apply TRUE)
endif()

file(GLOB_RECURSE _headers
    "${SRC_DIR}/*.h"
    "${SRC_DIR}/*.hpp"
)

set(_changed_count 0)

foreach(_header IN LISTS _headers)
    file(READ "${_header}" _content)
    set(_original "${_content}")

    # Extract all #include "..." directives.
    string(REGEX MATCHALL "#[ \t]*include[ \t]*\"[^\"]+\"" _directives "${_content}")

    foreach(_directive IN LISTS _directives)
        # Extract the include path without quotes.
        string(REGEX REPLACE "#[ \t]*include[ \t]*\"([^\"]+)\"" "\\1" _inc_path "${_directive}")

        # Skip already relative includes that start with '.'.
        if(_inc_path MATCHES "^\\.")
            continue()
        endif()

        # Skip generated export includes such as df0/.../export.hpp.
        if(_inc_path MATCHES "^df0/.*/export\\.hpp$")
            continue()
        endif()

        get_filename_component(_header_dir "${_header}" DIRECTORY)

        # Does the include resolve relative to this header?
        if(EXISTS "${_header_dir}/${_inc_path}")
            continue()
        endif()

        # Does it resolve relative to src root? (old -Isrc fallback)
        set(_src_candidate "${SRC_DIR}/${_inc_path}")
        if(EXISTS "${_src_candidate}")
            file(RELATIVE_PATH _rel_path "${_header_dir}" "${_src_candidate}")
            # Ensure forward slashes (CMake on Windows may produce backslashes).
            string(REPLACE "\\" "/" _rel_path "${_rel_path}")

            # Build old and new directive strings.
            set(_old_dir "#include \"${_inc_path}\"")
            set(_new_dir "#include \"${_rel_path}\"")

            # Replace all occurrences (safe for typical files).
            string(REPLACE "${_old_dir}" "${_new_dir}" _content "${_content}")

            message(STATUS "${_header}: ${_old_dir} -> ${_new_dir}")
            math(EXPR _changed_count "${_changed_count} + 1")
        endif()
    endforeach()

    if(NOT _content STREQUAL _original)
        if(_apply)
            file(WRITE "${_header}" "${_content}")
        endif()
    endif()
endforeach()

if(_apply)
    message(STATUS "Applied fixes to ${_changed_count} include directives.")
else()
    message(STATUS "Dry-run complete. ${_changed_count} include directives would be changed.")
    message(STATUS "Run again with -DAPPLY=ON to apply.")
endif()
