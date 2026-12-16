add_library(df0_fuzzy_match SHARED fuzzy_match.cpp)

find_package(rapidfuzz REQUIRED)
target_link_libraries(df0_fuzzy_match PRIVATE rapidfuzz::rapidfuzz df0_core)

install(TARGETS df0_fuzzy_match EXPORT df0_targets)
if(MSVC)
    install(FILES $<TARGET_PDB_FILE:df0_fuzzy_match> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/fuzzy_match")
generate_export_header(df0_fuzzy_match EXPORT_FILE_NAME generated/df0/fuzzy_match/export.hpp)

target_include_directories(df0_fuzzy_match PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/fuzzy_match/export.hpp
    DESTINATION include/df0/fuzzy_match
)
