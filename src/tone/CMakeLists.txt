cmake_minimum_required(VERSION 3.16)

project(Tone C)

include(../build/SynchronetMacros.cmake)

# From the makefile
separate_arguments(MAKE_C_FLAGS UNIX_COMMAND "${MAKE_C_FLAGS}")
add_compile_options(${MAKE_C_FLAGS})

if(WIN32)
	# Windows' own audio does, and SDL would replace main()
	set(WITHOUT_SDL_AUDIO ON CACHE BOOL "Disable SDL Audio")
endif()
if(MINGW)
	# Not those of the system that this is built on
	set(WITHOUT_ALSA ON CACHE BOOL "Disable ALSA Audio")
	set(WITHOUT_PORTAUDIO ON CACHE BOOL "Disable PortAudio Audio")
	set(WITHOUT_PULSEAUDIO ON CACHE BOOL "Disable PulseAudio Audio")
	add_link_options(-static)
endif()
if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 4)
	add_compile_options(/arch:IA32)
endif()

add_executable(tone tone.c)
require_lib(tone xpdev)

install(TARGETS tone DESTINATION bin)
