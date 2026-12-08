add_library(df0_rtf SHARED rtf/native/inlined/parser.cpp)

target_link_libraries(df0_rtf PRIVATE df0_core)

install(TARGETS df0_rtf EXPORT df0_targets)
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:df0_rtf> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/rtf")
generate_export_header(df0_rtf EXPORT_FILE_NAME generated/df0/rtf/export.hpp)

target_include_directories(df0_rtf PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/rtf/export.hpp
    DESTINATION include/df0/rtf
)
