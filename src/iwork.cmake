add_library(df0_iwork SHARED iwork/native/inlined/parser.cpp)

target_link_libraries(df0_iwork PRIVATE df0_core)

install(TARGETS df0_iwork EXPORT df0_targets)
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:df0_iwork> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/iwork")
generate_export_header(df0_iwork EXPORT_FILE_NAME generated/df0/iwork/export.hpp)

target_include_directories(df0_iwork PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/iwork/export.hpp
    DESTINATION include/df0/iwork
)
