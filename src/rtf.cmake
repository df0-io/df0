add_library(df0_rtf INTERFACE)

target_link_libraries(df0_rtf INTERFACE df0_core)

install(TARGETS df0_rtf EXPORT df0_targets)
