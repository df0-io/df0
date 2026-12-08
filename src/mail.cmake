add_library(df0_mail SHARED
    eml_parser.cpp
    pst_parser.cpp)

find_library(bfio bfio REQUIRED)
find_library(pff pff REQUIRED)
find_package(mailio CONFIG REQUIRED)
target_link_libraries(df0_mail PRIVATE ${bfio} ${pff} mailio::mailio df0_core)

install(TARGETS df0_mail EXPORT df0_targets)
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:df0_mail> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/mail")
generate_export_header(df0_mail EXPORT_FILE_NAME generated/df0/mail/export.hpp)

target_include_directories(df0_mail PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/mail/export.hpp
    DESTINATION include/df0/mail
)
