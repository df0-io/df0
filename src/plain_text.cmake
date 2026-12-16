add_library(df0_plain_text INTERFACE)

target_link_libraries(df0_plain_text INTERFACE df0_core)

install(TARGETS df0_plain_text EXPORT df0_targets)
