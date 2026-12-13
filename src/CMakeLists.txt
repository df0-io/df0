set(CMAKE_INSTALL_RPATH .)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

add_compile_definitions(DF0_ENABLE_SHORT_MACRO_NAMES)

add_subdirectory(wv2)

include(df0_resources.cmake)

include(core.cmake)
include(ole_utils.cmake)
include(base64.cmake)
include(odf_ooxml.cmake)
include(ole_office_formats.cmake)
include(audit.cmake)
include(html.cmake)
include(xml.cmake)
include(plain_text.cmake)
include(iwork.cmake)
include(xlsb.cmake)
include(rtf.cmake)
include(pdf.cmake)
include(office_formats.cmake)
include(ocr.cmake)
include(mail.cmake)
include(archives.cmake)
include(ai.cmake)

if(NOT DEFINED DF0_TOKENIZATION)
    set(DF0_TOKENIZATION OFF)
endif()

if(DF0_CT2)
    set(DF0_TOKENIZATION ON)
endif()

if(DF0_TOKENIZATION)
    include(tokenization.cmake)
endif()

if(DF0_CT2)
    include(ai_ct2.cmake)
endif()

if(DF0_LLAMA)
    include(ai_llama.cmake)
endif()

if(DF0_CT2)
    include(local_ai.cmake)
endif()

include(fuzzy_match.cmake)
include(content_type.cmake)

include(http.cmake)
include(openai.cmake)
include(cli.cmake)

file(GLOB HEADERS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "*.h" "*.hpp")

set(_df0_root_public_headers ${HEADERS})

# httplib_patched.h is a private cpp-httplib adapter. It carries cpp-httplib
# compile-time configuration macros and must never be installed as public API.
# Mixing cpp-httplib configuration across translation units that include the
# umbrella can break HTTP at runtime even when the client/server code itself
# is correct.
list(FILTER _df0_root_public_headers EXCLUDE REGEX "^httplib_patched\\.h$")

if(NOT DF0_CT2)
	list(FILTER _df0_root_public_headers EXCLUDE REGEX "^(local_ai_ct2_.*\\.h|local_ai_embed\\.h)$")
endif()

if(NOT DF0_LLAMA)
	list(FILTER _df0_root_public_headers EXCLUDE REGEX "^(local_ai_llama_.*\\.h|model_inference_config\\.h|model_inference_config_type\\.h)$")
endif()

if(NOT DF0_TOKENIZATION)
	# tokenization.hpp only resolves when its implementation headers under
	# tokenization/ are installed, which happens only when DF0_TOKENIZATION is on.
	list(FILTER _df0_root_public_headers EXCLUDE REGEX "^tokenization\\.hpp$")
endif()

if(NOT DF0_CT2 AND NOT DF0_LLAMA)
	# No local AI backend at all: exclude the generic local_ai_* headers too.
	list(FILTER _df0_root_public_headers EXCLUDE REGEX "^local_ai_.*\\.h$")
endif()

install(FILES ${_df0_root_public_headers} DESTINATION include/df0)

file(GLOB PIPELINE_HEADERS "pipeline/*.hpp")
install(FILES ${PIPELINE_HEADERS} DESTINATION include/df0/pipeline)

file(GLOB PLAIN_TEXT_HEADERS "plain_text/*.h" "plain_text/*.hpp")
install(FILES ${PLAIN_TEXT_HEADERS} DESTINATION include/df0/plain_text)

file(GLOB AUDIT_HEADERS "audit/*.hpp")
install(FILES ${AUDIT_HEADERS} DESTINATION include/df0/audit)

file(GLOB AUDIT_DETAIL_HEADERS "audit/detail/*.hpp")
install(FILES ${AUDIT_DETAIL_HEADERS} DESTINATION include/df0/audit/detail)

file(GLOB AUDIT_SERIALIZE_HEADERS "audit/serialize/*.hpp")
install(FILES ${AUDIT_SERIALIZE_HEADERS} DESTINATION include/df0/audit/serialize)

file(GLOB AUDIT_SINK_HEADERS "audit/sink/*.hpp")
install(FILES ${AUDIT_SINK_HEADERS} DESTINATION include/df0/audit/sink)

install(DIRECTORY archive/
	DESTINATION include/df0/archive
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY xml/
	DESTINATION include/df0/xml
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY office/
	DESTINATION include/df0/office
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY json/
	DESTINATION include/df0/json
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY doc/
	DESTINATION include/df0/doc
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

if(DF0_TOKENIZATION)
	install(DIRECTORY tokenization/
		DESTINATION include/df0/tokenization
		FILES_MATCHING
		PATTERN "*.h"
		PATTERN "*.hpp"
	)
endif()

if(DF0_CT2)
	install(DIRECTORY ai/ct2/
		DESTINATION include/df0/ai/ct2
		FILES_MATCHING
		PATTERN "*.h"
		PATTERN "*.hpp"
	)
endif()

if(DF0_LLAMA)
	install(DIRECTORY ai/llama_cpp/
		DESTINATION include/df0/ai/llama_cpp
		FILES_MATCHING
		PATTERN "*.h"
		PATTERN "*.hpp"
	)
endif()

install(DIRECTORY odf_ooxml/
	DESTINATION include/df0/odf_ooxml
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY xls/
	DESTINATION include/df0/xls
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY xlsb/
	DESTINATION include/df0/xlsb
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY html/
	DESTINATION include/df0/html
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY pdf/
	DESTINATION include/df0/pdf
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY ocr/
	DESTINATION include/df0/ocr
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY eml/
	DESTINATION include/df0/eml
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY pst/
	DESTINATION include/df0/pst
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY http/
	DESTINATION include/df0/http
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY rtf/
	DESTINATION include/df0/rtf
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY plain_text/
	DESTINATION include/df0/plain_text
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY iwork/
	DESTINATION include/df0/iwork
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY odfxml/
	DESTINATION include/df0/odfxml
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY ppt/
	DESTINATION include/df0/ppt
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

install(DIRECTORY openai/
	DESTINATION include/df0/openai
	FILES_MATCHING
	PATTERN "*.h"
	PATTERN "*.hpp"
)

include(GNUInstallDirs)

include(CMakePackageConfigHelpers)
configure_package_config_file(
	df0-config.cmake.in
	${CMAKE_CURRENT_BINARY_DIR}/df0-config.cmake
	INSTALL_DESTINATION lib/cmake/df0
	PATH_VARS CMAKE_INSTALL_DATADIR
)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/df0-config.cmake DESTINATION lib/cmake/df0)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/df0_resources.cmake DESTINATION lib/cmake/df0)

# Public umbrella CMake target mirroring df0/df0.hpp.
# Exported as `df0` so downstream consumers can choose to link
# the whole public API with a single target if they want.
add_library(df0_umbrella INTERFACE)

set(_df0_umbrella_public_libs
    df0_core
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
    df0_tokenization
)

foreach(_lib IN LISTS _df0_umbrella_public_libs)
    if(TARGET ${_lib})
        target_link_libraries(df0_umbrella INTERFACE ${_lib})
    endif()
endforeach()

if(TARGET df0_local_ai)
    target_link_libraries(df0_umbrella INTERFACE df0_local_ai)
endif()

set_target_properties(df0_umbrella PROPERTIES
    EXPORT_NAME df0
)

install(TARGETS df0_umbrella EXPORT df0_targets)

install(EXPORT df0_targets FILE df0-targets.cmake DESTINATION lib/cmake/df0)
