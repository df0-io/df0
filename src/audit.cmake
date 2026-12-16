add_library(df0_audit SHARED
    audit/cerr_redirection_mutex.cpp)

target_compile_features(df0_audit PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(df0_audit PUBLIC /Zc:__cplusplus /Zc:preprocessor)
endif()

target_include_directories(df0_audit PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(TARGETS df0_audit EXPORT df0_targets)
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:df0_audit> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/audit")
generate_export_header(df0_audit EXPORT_FILE_NAME generated/df0/audit/export.hpp)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/audit/export.hpp
    DESTINATION include/df0/audit
)
