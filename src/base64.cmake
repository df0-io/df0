add_library(df0_base64 SHARED base64.cpp)

find_library(base64 base64 REQUIRED)
target_link_libraries(df0_base64 PRIVATE ${base64} df0_core)
find_path(base64_inc_dir libbase64.h REQUIRED)
target_include_directories(df0_base64 PRIVATE ${base64_inc_dir})

install(TARGETS df0_base64 EXPORT df0_targets)
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:df0_base64> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/base64")
generate_export_header(df0_base64 EXPORT_FILE_NAME generated/df0/base64/export.hpp)

target_include_directories(df0_base64 PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/base64/export.hpp
    DESTINATION include/df0/base64
)
