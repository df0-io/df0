add_library(df0_odf_ooxml INTERFACE)

target_link_libraries(df0_odf_ooxml INTERFACE
    df0_xml
    df0_core)

install(TARGETS df0_odf_ooxml EXPORT df0_targets)
