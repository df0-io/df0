add_library(df0_xml INTERFACE)

target_link_libraries(df0_xml INTERFACE df0_core)

install(TARGETS df0_xml EXPORT df0_targets)
