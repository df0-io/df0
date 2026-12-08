# This script validates that every installed DF-0 public header is reachable
# from the umbrella header <include>/df0/df0.hpp via quote-relative includes.
#
# Rationale:
#   A header can be self-contained (compiles alone) and still be unreachable
#   from df0/df0.hpp. That is a packaging defect: a downstream consumer who
#   includes only the umbrella would never see that header. This script guards
#   against that class of regression and runs as a normal CTest test.
#
# "Reachable" here means the header appears somewhere in the transitive
# quote-include graph of df0/df0.hpp. Preprocessor conditionals are
# intentionally ignored: any #include "..." line in any visited header counts,
# regardless of whether some enclosing #ifdef would be active at build time.
# The umbrella is the single public entry point, so every installed header is
# expected to be wired into it (guarded or not).
#
# Usage:
#   cmake -DDF0_INCLUDE_DIR=<install>/include -P check_umbrella.cmake

if(NOT DEFINED DF0_INCLUDE_DIR)
    message(FATAL_ERROR "DF0_INCLUDE_DIR must be set to the installation's include directory.")
endif()

set(_umbrella "${DF0_INCLUDE_DIR}/df0/df0.hpp")
if(NOT EXISTS "${_umbrella}")
    message(FATAL_ERROR "Umbrella header not found: ${_umbrella}")
endif()

# Collect every installed public header (relative to the include root).
file(GLOB_RECURSE _installed_headers
    RELATIVE "${DF0_INCLUDE_DIR}"
    "${DF0_INCLUDE_DIR}/df0/*.h"
    "${DF0_INCLUDE_DIR}/df0/*.hpp"
)
list(SORT _installed_headers)

# Walk the transitive quote-include graph from the umbrella.
set(_worklist "${_umbrella}")
set(_visited "")

while(_worklist)
    list(POP_FRONT _worklist _current)
    if(NOT IS_ABSOLUTE "${_current}")
        get_filename_component(_current "${_current}" ABSOLUTE BASE_DIR "${DF0_INCLUDE_DIR}")
    endif()
    if(NOT EXISTS "${_current}")
        continue()
    endif()
    list(FIND _visited "${_current}" _idx)
    if(NOT _idx EQUAL -1)
        continue()
    endif()
    list(APPEND _visited "${_current}")

    get_filename_component(_current_dir "${_current}" DIRECTORY)

    # Quote-relative includes only. Angle-bracket includes are deliberately
    # ignored: DF-0 public headers must use BUILD-HEADERS-RELATIVE_INCLUDES
    # quote-relative form, so a public self-include via <...> would not be
    # part of the umbrella graph anyway.
    file(STRINGS "${_current}" _include_lines
        REGEX "^[ \t]*#[ \t]*include[ \t]*\"[^\"]+\"")

    foreach(_line IN LISTS _include_lines)
        string(REGEX MATCH "\"([^\"]+)\"" _match "${_line}")
        if(NOT CMAKE_MATCH_COUNT EQUAL 1)
            continue()
        endif()

        # Capture the include path immediately. Later regex operations (including
        # `if(<var> MATCHES ...)`) overwrite CMAKE_MATCH_1, so we must not rely
        # on it after this point.
        set(_include_path "${CMAKE_MATCH_1}")

        # Stable generated-export include paths are relative to include root.
        if(_include_path MATCHES "^df0/")
            set(_resolved "${DF0_INCLUDE_DIR}/${_include_path}")
        else()
            get_filename_component(
                _resolved
                "${_include_path}"
                ABSOLUTE
                BASE_DIR "${_current_dir}"
            )
        endif()

        list(APPEND _worklist "${_resolved}")
    endforeach()
endwhile()

# Convert the visited set into include-root-relative paths.
set(_reachable_rel "")
foreach(_f IN LISTS _visited)
    file(RELATIVE_PATH _rel "${DF0_INCLUDE_DIR}" "${_f}")
    list(APPEND _reachable_rel "${_rel}")
endforeach()

# Diff: installed headers minus reachable headers.
set(_unreachable "")
foreach(_h IN LISTS _installed_headers)
    list(FIND _reachable_rel "${_h}" _idx)
    if(_idx EQUAL -1)
        list(APPEND _unreachable "${_h}")
    endif()
endforeach()

if(_unreachable)
    list(SORT _unreachable)
    set(_pretty "")
    foreach(_item IN LISTS _unreachable)
        string(APPEND _pretty "\n  - ${_item}")
    endforeach()
    message(FATAL_ERROR
        "The following installed public headers are not reachable from "
        "df0/df0.hpp via quote-relative includes:${_pretty}\n"
        "Either add them to the umbrella (typically behind the same feature "
        "guard as the corresponding sub-target) or stop installing them.")
endif()

list(LENGTH _installed_headers _count)
message(STATUS
    "Umbrella reachability OK: all ${_count} installed public headers reachable from df0/df0.hpp.")
