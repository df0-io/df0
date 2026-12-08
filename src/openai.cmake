add_library(df0_openai SHARED
    openai/native/inlined/chat.cpp
    openai/native/inlined/analyze_data.cpp
    openai/native/inlined/classify.cpp
    openai/native/inlined/detect_sentiment.cpp
    openai/native/inlined/embed.cpp
    openai/native/inlined/extract_entities.cpp
    openai/native/inlined/extract_keywords.cpp
    openai/native/inlined/find.cpp
    openai/native/inlined/summarize.cpp
    openai/native/inlined/text_to_speech.cpp
    openai/native/inlined/transcribe.cpp
    openai/native/inlined/translate_to.cpp)

find_package(Boost REQUIRED COMPONENTS json)
target_link_libraries(df0_openai
    PUBLIC
        df0_base64
        df0_ai
        df0_http
    PRIVATE
        df0_core
        Boost::json
)

install(TARGETS df0_openai EXPORT df0_targets)
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:df0_openai> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/openai")
generate_export_header(df0_openai EXPORT_FILE_NAME generated/df0/openai/export.hpp)

target_include_directories(df0_openai PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)

install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/openai/export.hpp
    DESTINATION include/df0/openai
)
