add_library(df0_html SHARED html_parser.cpp html_writer.cpp html_exporter.cpp)

find_library(lexbor lexbor REQUIRED)
target_link_libraries(df0_html PRIVATE ${lexbor} df0_core df0_base64)
find_path(boost_algorithm_inc_dir boost/algorithm/string.hpp REQUIRED)
target_include_directories(df0_html PRIVATE ${boost_algorithm_inc_dir})

install(TARGETS df0_html EXPORT df0_targets)
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:df0_html> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/html")
generate_export_header(df0_html EXPORT_FILE_NAME generated/df0/html/export.hpp)

target_include_directories(df0_html PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/html/export.hpp
    DESTINATION include/df0/html
)
