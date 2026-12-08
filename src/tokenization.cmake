add_library(df0_tokenization SHARED
    tokenization/native/inlined/tokenizer.cpp
    tokenization/sentencepiece/outlined/backend.cpp
)

target_compile_features(df0_tokenization PUBLIC cxx_std_20)
target_compile_definitions(df0_tokenization PUBLIC DF0_TOKENIZATION)

target_link_libraries(df0_tokenization PRIVATE df0_core)

find_library(sentencepiece_LIBRARIES sentencepiece REQUIRED)

if(MSVC)
    find_package(absl CONFIG REQUIRED)
    list(APPEND sentencepiece_LIBRARIES
        absl::strings
        absl::flags
        absl::flags_parse
        absl::log
        absl::check)

    find_package(protobuf CONFIG REQUIRED)
    list(APPEND sentencepiece_LIBRARIES protobuf::libprotobuf-lite)
endif()

target_link_libraries(df0_tokenization PRIVATE ${sentencepiece_LIBRARIES})

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/tokenization")
generate_export_header(df0_tokenization EXPORT_FILE_NAME generated/df0/tokenization/export.hpp)

target_include_directories(df0_tokenization PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>
)

install(TARGETS df0_tokenization EXPORT df0_targets)
install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/tokenization/export.hpp
    DESTINATION include/df0/tokenization
)

if(MSVC)
    install(FILES $<TARGET_PDB_FILE:df0_tokenization> DESTINATION bin CONFIGURATIONS Debug)
endif()
