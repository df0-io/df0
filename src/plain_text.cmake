add_library(df0_plain_text SHARED plain_text/native/inlined/parser.cpp)

target_link_libraries(df0_plain_text PRIVATE df0_core)

install(TARGETS df0_plain_text EXPORT df0_targets)
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:df0_plain_text> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
generate_export_header(df0_plain_text EXPORT_FILE_NAME plain_text_export.h)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/plain_text_export.h DESTINATION include/df0)
