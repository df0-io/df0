add_library(df0_iwork INTERFACE)

target_link_libraries(df0_iwork INTERFACE df0_core)

install(TARGETS df0_iwork EXPORT df0_targets)

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/iwork")
generate_export_header(df0_iwork EXPORT_FILE_NAME generated/df0/iwork/export.hpp)

target_include_directories(df0_iwork INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/iwork/export.hpp
    DESTINATION include/df0/iwork
)
