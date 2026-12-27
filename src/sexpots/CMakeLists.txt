cmake_minimum_required(VERSION 3.16)

# As in the MSVC projects: static runtime for Debug, DLL runtime for Release
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<IF:$<CONFIG:Debug>,Debug,DLL>")
# For the libraries whose minimum CMake version predates the setting above
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)

project(SExPOTS C)

INCLUDE(../build/SynchronetMacros.cmake)
INCLUDE (CheckIncludeFiles)

option(WITH_DMODEM "Include the D-Modem software modem, for SIP calls" OFF)
set(CRYPTO_BACKEND "" CACHE STRING "Crypto for D-Modem: Botan or OpenSSL")
option(WITHOUT_MOSQUITTO "Build without Mosquitto (MQTT) support" OFF)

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
endif()
# SEXPOTS makes no sound
foreach(AUDIO OSS SDL_AUDIO ALSA PORTAUDIO PULSEAUDIO PIPEWIRE COREAUDIO)
	set(WITHOUT_${AUDIO} ON CACHE BOOL "Build xpdev without ${AUDIO}")
endforeach()

add_executable(sexpots ${SOURCE})
require_libs(sexpots xpdev comio)

target_include_directories(sexpots PRIVATE ../sbbs3)
target_compile_definitions(sexpots PRIVATE TELNET_NO_DLL $<$<CONFIG:Debug>:_DEBUG>)

# In the source directory, where sexpots.c would include them from anyway
add_custom_target(gitinfo
	COMMAND ${CMAKE_COMMAND}
		-DOUT=${CMAKE_CURRENT_SOURCE_DIR}/git_hash.h
		-DBRANCH_OUT=${CMAKE_CURRENT_SOURCE_DIR}/git_branch.h
		-DSRCDIR=${CMAKE_CURRENT_SOURCE_DIR}
		-P ${SYNCHRONET_BUILD_DIR}/gitinfo.cmake
	VERBATIM)
add_dependencies(sexpots gitinfo)

# From the makefile. Not for D-Modem, which has its own.
separate_arguments(SEXPOTS_C_FLAGS UNIX_COMMAND "${SEXPOTS_C_FLAGS}")
foreach(TARGET sexpots xpdev comio)
	if(NOT MSVC)
		target_compile_options(${TARGET} PRIVATE
			$<$<CONFIG:Debug>:-Wall> $<$<CONFIG:Debug>:-Wno-char-subscripts>)
	endif()
	target_compile_options(${TARGET} PRIVATE ${SEXPOTS_C_FLAGS})
endforeach()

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
	set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT sexpots)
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
if(MSVC AND NOT WITHOUT_MOSQUITTO)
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
endif()
if(NOT WIN32 AND NOT WITHOUT_MOSQUITTO)
	find_package(PkgConfig QUIET)
	if(PkgConfig_FOUND)
		pkg_check_modules(MOSQUITTO QUIET IMPORTED_TARGET libmosquitto>=1.6.9)
		if(MOSQUITTO_FOUND)
			target_compile_definitions(sexpots PRIVATE USE_MOSQUITTO)
			target_link_libraries(sexpots PkgConfig::MOSQUITTO)
		endif()
	endif()
endif()

if(MINGW)
	# Not -static-libstdc++: libre adds -lstdc++, which would be the DLL
	target_link_options(sexpots PRIVATE -static)
endif()

# For test_sip.py, test_callout.py and test_callout_serial.py
if(UNIX)
	if(WITH_DMODEM)
		add_executable(embed_cat EXCLUDE_FROM_ALL
			${CMAKE_CURRENT_BINARY_DIR}/dmodem/src/dmodem/frontend/embed/test/embed_cat.c)
		target_link_libraries(embed_cat dmodem_embed)
		set_target_properties(embed_cat PROPERTIES LINKER_LANGUAGE CXX
			RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
	endif()
	# Needs a linker with --wrap (GNU ld or LLD)
	get_target_property(SEXPOTS_LIBS sexpots LINK_LIBRARIES)
	get_target_property(SEXPOTS_INCLUDES sexpots INCLUDE_DIRECTORIES)
	get_target_property(SEXPOTS_DEFINES sexpots COMPILE_DEFINITIONS)
	add_executable(test_callout_serial EXCLUDE_FROM_ALL ${SOURCE} test_callout_serial.c)
	target_link_libraries(test_callout_serial ${SEXPOTS_LIBS})
	target_include_directories(test_callout_serial PRIVATE ${SEXPOTS_INCLUDES})
	target_compile_definitions(test_callout_serial PRIVATE ${SEXPOTS_DEFINES})
	add_dependencies(test_callout_serial gitinfo)
	set_target_properties(test_callout_serial PROPERTIES
		RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
	foreach(FUNC comGetModemStatus comRaiseDTR comLowerDTR comWriteBuf comDrainOutput)
		target_link_options(test_callout_serial PRIVATE -Wl,--wrap=${FUNC})
	endforeach()
endif()

install(TARGETS sexpots DESTINATION bin)
