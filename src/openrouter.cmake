add_library(df0_openrouter INTERFACE)

target_link_libraries(df0_openrouter INTERFACE
    df0_base64
    df0_ai
    df0_http
)

install(TARGETS df0_openrouter EXPORT df0_targets)

target_include_directories(df0_openrouter INTERFACE
    $<INSTALL_INTERFACE:include>)
