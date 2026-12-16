add_library(df0_xlsb INTERFACE)

target_link_libraries(df0_xlsb INTERFACE
    df0_core)

install(TARGETS df0_xlsb EXPORT df0_targets)
