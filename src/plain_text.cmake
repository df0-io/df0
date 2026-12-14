add_library(df0_plain_text INTERFACE)

target_link_libraries(df0_plain_text INTERFACE df0_core)

install(TARGETS df0_plain_text EXPORT df0_targets)

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/plain_text")
generate_export_header(df0_plain_text EXPORT_FILE_NAME generated/df0/plain_text/export.hpp)

target_include_directories(df0_plain_text INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/plain_text/export.hpp
    DESTINATION include/df0/plain_text
)
