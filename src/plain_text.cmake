add_library(df0_plain_text SHARED plain_text/native/inlined/parser.cpp)

target_link_libraries(df0_plain_text PRIVATE df0_core)

install(TARGETS df0_plain_text EXPORT df0_targets)
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:df0_plain_text> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/plain_text")
generate_export_header(df0_plain_text EXPORT_FILE_NAME generated/df0/plain_text/export.hpp)

target_include_directories(df0_plain_text PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/plain_text/export.hpp
    DESTINATION include/df0/plain_text
)
