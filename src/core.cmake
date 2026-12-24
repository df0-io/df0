add_library(df0_core SHARED
    iconv_wrapper.cpp
    zip/reader.cpp
    deflate/zlib_ng/outlined/decoder.cpp
    unique_identifier_globals.cpp
    error.cpp
    boost_datetime_wrapper.cpp
    boost_dll_wrapper.cpp
    json/boost_json/outlined/value.cpp
    charset_detector.cpp
    boost_demangle_wrapper.cpp)

target_compile_features(df0_core PUBLIC cxx_std_20)
if(MSVC)
    add_definitions(-DMSVC_BUILD)
    target_compile_options(df0_core PUBLIC /Zc:__cplusplus /Zc:preprocessor)
endif()

find_package(Boost REQUIRED COMPONENTS filesystem system json)
find_package(magic_enum CONFIG REQUIRED)
find_package(zlib-ng CONFIG REQUIRED)

if(TARGET zlib-ng::zlib_ng)
    set(DF0_ZLIB_NG_TARGET zlib-ng::zlib_ng)
elseif(TARGET zlib-ng::zlib)
    set(DF0_ZLIB_NG_TARGET zlib-ng::zlib)
else()
    message(FATAL_ERROR "Could not determine zlib-ng imported target")
endif()
find_package(Iconv REQUIRED)
find_library(charsetdetect charsetdetect REQUIRED)
find_path(charsetdetect_inc_dir charsetdetect.h REQUIRED)
target_link_libraries(df0_core PRIVATE
    Boost::filesystem Boost::system Boost::json magic_enum::magic_enum
    ${DF0_ZLIB_NG_TARGET} Iconv::Iconv ${charsetdetect})
target_link_libraries(df0_core PUBLIC magic_enum::magic_enum)
if(${CMAKE_SYSTEM_NAME} MATCHES "Linux")
    target_link_libraries(df0_core PRIVATE dl)
endif()

target_include_directories(df0_core PRIVATE ${charsetdetect_inc_dir})
target_include_directories(df0_core PUBLIC $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}>) # for version.h

# Enable access to SDK headers
target_include_directories(df0_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}> # during building headers are in the source tree
    $<INSTALL_INTERFACE:include>) # after installation headers are in include/df0

install(TARGETS df0_core EXPORT df0_targets)
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/zip.hpp
    ${CMAKE_CURRENT_SOURCE_DIR}/deflate.hpp
    ${CMAKE_CURRENT_SOURCE_DIR}/stream.hpp
    DESTINATION include/df0
)
install(DIRECTORY
    ${CMAKE_CURRENT_SOURCE_DIR}/zip
    ${CMAKE_CURRENT_SOURCE_DIR}/deflate
    ${CMAKE_CURRENT_SOURCE_DIR}/stream
    DESTINATION include/df0
    FILES_MATCHING PATTERN "*.hpp"
)
if(MSVC)
	install(FILES $<TARGET_PDB_FILE:df0_core> DESTINATION bin CONFIGURATIONS Debug)
endif()

include(GenerateExportHeader)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/df0")
generate_export_header(df0_core EXPORT_FILE_NAME generated/df0/export.hpp)
target_include_directories(df0_core PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/df0/export.hpp DESTINATION include/df0)
