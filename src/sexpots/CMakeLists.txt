cmake_minimum_required(VERSION 3.16)

# As in the MSVC projects: static runtime for Debug, DLL runtime for Release
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<IF:$<CONFIG:Debug>,Debug,DLL>")
# For the libraries whose minimum CMake version predates the setting above
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)

project(SExPOTS C)

INCLUDE(../build/SynchronetMacros.cmake)
INCLUDE (CheckIncludeFiles)

option(WITH_DMODEM "Include the D-Modem software modem, for SIP calls" OFF)

set(SOURCE
	../sbbs3/telnet.c
	callout.c
	sexpots.c
)
if(WIN32)
	enable_language(RC)
	list(APPEND SOURCE sexpots.rc)
	# WSAPoll() needs Windows Vista
	set(XPDEV_WINVER 0x0600 CACHE STRING "Minimum Windows version (WINVER)")
	set(WITHOUT_SDL_AUDIO ON CACHE BOOL "Disable SDL Audio")
endif()

add_executable(sexpots ${SOURCE})
require_libs(sexpots xpdev comio)

target_include_directories(sexpots PRIVATE ../sbbs3)
target_compile_definitions(sexpots PRIVATE TELNET_NO_DLL $<$<CONFIG:Debug>:_DEBUG>)

# In the source directory, where the GNU make build puts them too: sexpots.c
# would include those in place of any in the build directory
add_custom_target(gitinfo
	COMMAND ${CMAKE_COMMAND}
		-DOUT=${CMAKE_CURRENT_SOURCE_DIR}/git_hash.h
		-DBRANCH_OUT=${CMAKE_CURRENT_SOURCE_DIR}/git_branch.h
		-DSRCDIR=${CMAKE_CURRENT_SOURCE_DIR}
		-P ${SYNCHRONET_BUILD_DIR}/gitinfo.cmake
	VERBATIM)
add_dependencies(sexpots gitinfo)

if(MSVC)
	target_compile_options(sexpots PRIVATE /W3)
	# For CPUs without SSE (D-Modem still needs SSE2)
	foreach(TARGET sexpots xpdev comio)
		target_compile_options(${TARGET} PRIVATE /arch:IA32)
	endforeach()
	# OpenSSL comes from vcpkg
	if(DEFINED ENV{VCPKG_ROOT})
		list(APPEND CMAKE_PREFIX_PATH "$ENV{VCPKG_ROOT}/installed/x86-windows")
	endif()
	list(APPEND CMAKE_PREFIX_PATH "C:/vcpkg/installed/x86-windows")
	find_package(OpenSSL 3.0 QUIET)
endif()

if(WITH_DMODEM)
	enable_language(CXX)
	if(NOT CRYPTO_BACKEND)
		if(Botan_ROOT)
			set(CRYPTO_BACKEND Botan)
		else()
			set(CRYPTO_BACKEND OpenSSL)
		endif()
	endif()
	# Here too, for the libraries that sexpots gets from D-Modem
	if(CRYPTO_BACKEND STREQUAL "Botan")
		find_package(Botan 3.13 CONFIG REQUIRED)
	else()
		find_package(OpenSSL REQUIRED)
	endif()
	add_subdirectory(../../3rdp/build/dmodem dmodem EXCLUDE_FROM_ALL)
	target_compile_definitions(sexpots PRIVATE USE_DMODEM)
	target_link_libraries(sexpots dmodem_embed)
endif()

# Optional MQTT support (publishes line state, caller and log to a broker)
if(MSVC)
	set(MOSQUITTO_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../3rdp/win32.release/mosquitto)
	target_compile_definitions(sexpots PRIVATE USE_MOSQUITTO)
	target_include_directories(sexpots PRIVATE ${MOSQUITTO_DIR}/include)
	target_link_libraries(sexpots ${MOSQUITTO_DIR}/bin/mosquitto.lib)

	# mosquitto.dll needs OpenSSL's DLLs, whatever D-Modem uses
	set(RUNTIME_DLLS ${MOSQUITTO_DIR}/bin/mosquitto.dll)
	get_filename_component(OPENSSL_BIN "${OPENSSL_INCLUDE_DIR}/../bin" ABSOLUTE)
	foreach(DLL libcrypto-3 libssl-3)
		if(EXISTS ${OPENSSL_BIN}/${DLL}.dll)
			list(APPEND RUNTIME_DLLS ${OPENSSL_BIN}/${DLL}.dll)
		endif()
	endforeach()
	if(WITH_DMODEM AND TARGET botan::botan)
		get_target_property(BOTAN_TYPE botan::botan TYPE)
		if(NOT BOTAN_TYPE STREQUAL "STATIC_LIBRARY")
			list(APPEND RUNTIME_DLLS $<TARGET_FILE:botan::botan>)
		endif()
	endif()
	add_custom_command(TARGET sexpots POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			${RUNTIME_DLLS} $<TARGET_FILE_DIR:sexpots>
		VERBATIM)
	set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT sexpots)
endif()
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND AND NOT WIN32)
	pkg_check_modules(MOSQUITTO QUIET libmosquitto>=1.6.9)
	if(MOSQUITTO_FOUND)
		target_compile_definitions(sexpots PRIVATE USE_MOSQUITTO)
		target_include_directories(sexpots PRIVATE ${MOSQUITTO_INCLUDE_DIRS})
		target_link_libraries(sexpots ${MOSQUITTO_LIBRARIES})
	endif()
endif()

install(TARGETS sexpots DESTINATION bin)
