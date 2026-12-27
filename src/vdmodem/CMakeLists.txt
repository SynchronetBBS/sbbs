cmake_minimum_required(VERSION 3.16)

# Static runtime for Debug, DLL runtime for Release
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<IF:$<CONFIG:Debug>,Debug,DLL>")
# For the libraries whose minimum CMake version predates the setting above
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)

project(SVDM C)

if(NOT WIN32)
	message(FATAL_ERROR "SVDM is only for Windows")
endif()

include(../build/SynchronetMacros.cmake)

set(XPDEV_WINVER 0x0600 CACHE STRING "Minimum Windows version (WINVER)")
set(WITHOUT_SDL_AUDIO ON CACHE BOOL "Disable SDL Audio")

add_executable(svdm
	../encode/utf8.c
	../sbbs3/findstr.c
	../sbbs3/nopen.c
	../sbbs3/str_util.c
	../sbbs3/telnet.c
	vdmodem.c
)
require_libs(svdm xpdev)
target_include_directories(svdm PRIVATE ../sbbs3 ../encode)
target_compile_definitions(svdm PRIVATE TELNET_NO_DLL SBBS_EXPORTS $<$<CONFIG:Debug>:_DEBUG>)
if(MSVC)
	target_compile_options(svdm PRIVATE /W3 /sdl)
	# For CPUs without SSE
	foreach(TARGET svdm xpdev)
		target_compile_options(${TARGET} PRIVATE /arch:IA32)
	endforeach()
	set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT svdm)
endif()

# In the source directory, where vdmodem.c would include them from anyway
add_custom_target(gitinfo
	COMMAND ${CMAKE_COMMAND}
		-DOUT=${CMAKE_CURRENT_SOURCE_DIR}/git_hash.h
		-DBRANCH_OUT=${CMAKE_CURRENT_SOURCE_DIR}/git_branch.h
		-DSRCDIR=${CMAKE_CURRENT_SOURCE_DIR}
		-P ${SYNCHRONET_BUILD_DIR}/gitinfo.cmake
	VERBATIM)
add_dependencies(svdm gitinfo)
