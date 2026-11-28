add_library(df0_ole_office_formats SHARED
    doc/native/inlined/parser.cpp
    doc/wv2/outlined/reader.cpp
    ppt/native/inlined/parser.cpp
    xls/native/inlined/parser.cpp)

target_link_libraries(df0_ole_office_formats
    PUBLIC
        df0_audit
    PRIVATE
        df0_wv2
        df0_core
        df0_ole_utils)

install(TARGETS df0_ole_office_formats EXPORT df0_targets)
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:df0_ole_office_formats> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
generate_export_header(df0_ole_office_formats EXPORT_FILE_NAME ole_office_formats_export.h)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ole_office_formats_export.h DESTINATION include/df0)
