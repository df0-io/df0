add_library(df0_iwork INTERFACE)

target_link_libraries(df0_iwork INTERFACE df0_core)

install(TARGETS df0_iwork EXPORT df0_targets)
