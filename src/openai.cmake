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
generate_export_header(df0_openai EXPORT_FILE_NAME openai_export.h)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/openai_export.h DESTINATION include/df0)
