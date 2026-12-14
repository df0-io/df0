add_library(df0_openai INTERFACE)

target_link_libraries(df0_openai INTERFACE
    df0_base64
    df0_ai
    df0_http
)

install(TARGETS df0_openai EXPORT df0_targets)

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/openai")
generate_export_header(df0_openai EXPORT_FILE_NAME generated/df0/openai/export.hpp)

target_include_directories(df0_openai INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/openai/export.hpp
    DESTINATION include/df0/openai
)
