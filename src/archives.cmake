add_library(df0_archives SHARED
    archive/native/inlined/parser.cpp
    archive/libarchive/outlined/reader.cpp)

find_package(LibArchive REQUIRED)
target_link_libraries(df0_archives PRIVATE LibArchive::LibArchive df0_core)

install(TARGETS df0_archives EXPORT df0_targets)
if(MSVC)
    install(FILES $<TARGET_PDB_FILE:df0_archives> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/archive")
generate_export_header(df0_archives EXPORT_FILE_NAME generated/df0/archive/export.hpp)

target_include_directories(df0_archives PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/archive/export.hpp
    DESTINATION include/df0/archive
)
