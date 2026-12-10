
message(STATUS "DF0_CT2 enabled: Building CT2 backend.")

add_library(df0_ai_ct2 SHARED
    ai/ct2/runner.cpp
    ai/ct2/ctranslate2/outlined/backend.cpp)

target_compile_definitions(df0_ai_ct2 PUBLIC DF0_CT2)

find_package(Boost REQUIRED COMPONENTS filesystem system json)
find_package(ctranslate2 CONFIG REQUIRED)

target_link_libraries(df0_ai_ct2
    PRIVATE
        df0_core
        df0_ai
        Boost::filesystem
        Boost::system
        Boost::json
        CTranslate2::ctranslate2
    PUBLIC
        df0_tokenization
)

df0_find_resource(FLAN_T5_FULL_PATH REL_PATH "flan-t5-large-ct2-int8" REQUIRED)
df0_target_resources(df0_ai_ct2 "flan-t5-large-ct2-int8" SOURCE "${FLAN_T5_FULL_PATH}")

df0_find_resource(E5_MODEL_FULL_PATH REL_PATH "multilingual-e5-small-ct2-int8" REQUIRED)
df0_target_resources(df0_ai_ct2 "multilingual-e5-small-ct2-int8" SOURCE "${E5_MODEL_FULL_PATH}")

if(MSVC)
    install(FILES $<TARGET_PDB_FILE:df0_ai_ct2> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/ai/ct2")

generate_export_header(
    df0_ai_ct2
    EXPORT_FILE_NAME generated/df0/ai/ct2/export.hpp
)

target_include_directories(df0_ai_ct2 PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>
)

install(TARGETS df0_ai_ct2 EXPORT df0_targets)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/ai/ct2/export.hpp
    DESTINATION include/df0/ai/ct2
)
