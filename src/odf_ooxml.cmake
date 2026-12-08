add_library(df0_odf_ooxml SHARED
    common_xml_document_parser.cpp
    odf_ooxml/native/inlined/parser.cpp
    odfxml/native/inlined/parser.cpp)

target_link_libraries(df0_odf_ooxml PRIVATE
    df0_xml
    df0_core
    df0_ole_utils)

install(TARGETS df0_odf_ooxml EXPORT df0_targets)
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:df0_odf_ooxml> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/odf_ooxml")
generate_export_header(df0_odf_ooxml EXPORT_FILE_NAME generated/df0/odf_ooxml/export.hpp)

target_include_directories(df0_odf_ooxml PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/odf_ooxml/export.hpp
    DESTINATION include/df0/odf_ooxml
)
