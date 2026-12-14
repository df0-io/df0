add_library(df0_xlsb INTERFACE)

target_link_libraries(df0_xlsb INTERFACE
    df0_core)

install(TARGETS df0_xlsb EXPORT df0_targets)

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/xlsb")
generate_export_header(df0_xlsb EXPORT_FILE_NAME generated/df0/xlsb/export.hpp)

target_include_directories(df0_xlsb INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/xlsb/export.hpp
    DESTINATION include/df0/xlsb
)
