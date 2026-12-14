add_library(df0_openai INTERFACE)

target_link_libraries(df0_openai INTERFACE
    df0_base64
    df0_ai
    df0_http
)

install(TARGETS df0_openai EXPORT df0_targets)

target_include_directories(df0_openai INTERFACE
    $<INSTALL_INTERFACE:include>)
