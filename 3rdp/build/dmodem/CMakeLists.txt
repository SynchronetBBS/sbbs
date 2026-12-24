# Build only the embedded SIP libraries from the two local archives.
cmake_minimum_required(VERSION 3.18)
project(SexpotsDModem DESCRIPTION "Embedded SIP modem for SEXPOTS" LANGUAGES C CXX)

if(CRYPTO_BACKEND STREQUAL "Botan")
    set(DMODEM_CRYPTO botan3 CACHE STRING "libre backend" FORCE)
    find_package(Botan 3.13 CONFIG REQUIRED)
    # Synchronet builds a static-only Botan. libre links botan::botan.
    if(NOT TARGET botan::botan AND TARGET botan::botan-static)
        add_library(botan::botan ALIAS botan::botan-static)
    endif()
elseif(CRYPTO_BACKEND STREQUAL "OpenSSL")
    set(DMODEM_CRYPTO openssl CACHE STRING "libre backend" FORCE)
    find_package(OpenSSL REQUIRED)
else()
    message(FATAL_ERROR "SEXPOTS SIP requires CRYPTO_BACKEND=Botan or OpenSSL")
endif()

set(dist "${CMAKE_CURRENT_SOURCE_DIR}/../../dist")
set(src "${CMAKE_CURRENT_BINARY_DIR}/src")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${dist}/dmodem.tar.xz" "${dist}/libre.tar.xz")

# Unpack only on a change. An interrupted extraction has no stamp.
file(SHA256 "${dist}/dmodem.tar.xz" dm_hash)
file(SHA256 "${dist}/libre.tar.xz" re_hash)
string(SHA256 fingerprint "${dm_hash}${re_hash}")
set(stamp "${src}/dmodem/.${fingerprint}")
if(NOT EXISTS "${stamp}")
    file(REMOVE_RECURSE "${src}/dmodem" "${src}/libre")
    file(MAKE_DIRECTORY "${src}")
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.24)
        set(touch TOUCH)
    endif()
    foreach(archive dmodem libre)
        file(ARCHIVE_EXTRACT INPUT "${dist}/${archive}.tar.xz" DESTINATION "${src}" ${touch})
    endforeach()
    file(TOUCH "${stamp}")
endif()

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lib")
set(CMAKE_DISABLE_FIND_PACKAGE_ZLIB ON)
set(DMODEM_LIBRE_SOURCE_DIR "${src}/libre" CACHE PATH "Vendored libre" FORCE)
set(DMODEM_LIBRE system CACHE STRING "Never fetch libre" FORCE)
if(WIN32)
    # Match the Windows API level in libre.
    set(DMODEM_WINNT 0x0A00 CACHE STRING "Windows target")
endif()
if(MINGW)
    set(clock_header "-include${CMAKE_CURRENT_SOURCE_DIR}/mingw_clock.h")
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:${clock_header}>")
endif()
set(DMODEM_PREFER_CLANG OFF)
set(DMODEM_EMBED_SIP_ONLY ON)
set(DMODEM_TESTS OFF)
set(DMODEM_USB OFF)
set(DMODEM_LTO OFF)
set(DMODEM_ARI OFF)
set(DMODEM_DPBX OFF)
set(DMODEM_ASTERISK OFF)
set(DMODEM_FREESWITCH OFF)
add_subdirectory("${src}/dmodem" modem EXCLUDE_FROM_ALL)

# Visual Studio omits EXCLUDE_FROM_ALL subprojects from the parent solution
# unless a top-level target depends on them. Pull in only the embedded modem.
add_custom_target(sexpots_dmodem ALL)
add_dependencies(sexpots_dmodem dmodem_embed)

if(CRYPTO_BACKEND STREQUAL "Botan")
    # libre includes botan/ffi.h directly. Its MSVC fallback assumes DLL
    # imports unless BOTAN_DLL is defined. Follow the target libre uses,
    # including the alias for a static-only SDK.
    get_target_property(botan_type botan::botan TYPE)
    if(botan_type STREQUAL "STATIC_LIBRARY")
        target_compile_definitions(re-objs PRIVATE BOTAN_DLL=)
    endif()
    if(MSVC)
        # The MSBuild packaging step needs the same linkage decision.
        file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/botan-linkage.txt"
            CONTENT "${botan_type}\n")
    endif()
endif()
if(MINGW)
    target_sources(re-objs PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/mingw_clock.cpp")
    # time.c requests localtime_r before including time.h. Preserve that
    # request when the compatibility header includes time.h first.
    set_source_files_properties("${src}/libre/src/fmt/time.c" "${src}/libre/src/tmr/tmr.c"
        TARGET_DIRECTORY re-objs PROPERTIES COMPILE_OPTIONS "${clock_header}"
        COMPILE_DEFINITIONS "_POSIX_C_SOURCE=200809L")
endif()
if(MSVC)
    target_compile_definitions(re-objs PRIVATE DISABLE_RE_ARG)
else()
    # The GNU make link uses the same platform and crypto libraries as re.
    get_target_property(re_build re BINARY_DIR)
    configure_file("${re_build}/libre.pc" libre.pc COPYONLY)
endif()
