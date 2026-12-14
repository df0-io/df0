add_library(df0_rtf INTERFACE)

target_link_libraries(df0_rtf INTERFACE df0_core)

install(TARGETS df0_rtf EXPORT df0_targets)

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/rtf")
generate_export_header(df0_rtf EXPORT_FILE_NAME generated/df0/rtf/export.hpp)

target_include_directories(df0_rtf INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/rtf/export.hpp
    DESTINATION include/df0/rtf
)
