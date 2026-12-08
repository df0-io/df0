add_library(df0_xlsb SHARED
    xlsb/native/inlined/parser.cpp)

target_link_libraries(df0_xlsb PRIVATE
    df0_core
    df0_ole_utils)

install(TARGETS df0_xlsb EXPORT df0_targets)
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:df0_xlsb> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/xlsb")
generate_export_header(df0_xlsb EXPORT_FILE_NAME generated/df0/xlsb/export.hpp)

target_include_directories(df0_xlsb PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/xlsb/export.hpp
    DESTINATION include/df0/xlsb
)
