add_library(df0_http SHARED
    http_server.cpp
    post.cpp
    ssl_certificate.cpp
    http_listener.cpp
    httplib_wrapper.cpp
)

find_package(httplib CONFIG REQUIRED COMPONENTS OpenSSL)

target_link_libraries(df0_http PRIVATE httplib::httplib df0_core df0_content_type)

install(TARGETS df0_http EXPORT df0_targets)
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:df0_http> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0/http")
generate_export_header(df0_http EXPORT_FILE_NAME generated/df0/http/export.hpp)
target_include_directories(df0_http PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
    $<INSTALL_INTERFACE:include>)
install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/http/export.hpp
    DESTINATION include/df0/http
)
