# For the programs that use the External Program SDK or Synchronet's libraries

# Not relative to this file when xtrn is a copy, made by install-sbbs.mk
set(SRC_ROOT ${CMAKE_CURRENT_LIST_DIR}/../../src CACHE PATH "Synchronet's src directory")
include(${SRC_ROOT}/build/SynchronetMacros.cmake)

# From the makefile
separate_arguments(MAKE_C_FLAGS UNIX_COMMAND "${MAKE_C_FLAGS}")
add_compile_options(${MAKE_C_FLAGS})

if(WIN32)
	# Console programs
	set(WITHOUT_GDI ON CACHE BOOL "Disable GDI video support")
	set(WITHOUT_SDL ON CACHE BOOL "Disable SDL")
	set(WITHOUT_X11 ON CACHE BOOL "Disable X11 video support")
	set(WITHOUT_SDL_AUDIO ON CACHE BOOL "Disable SDL Audio")
endif()
if(MINGW)
	# Not those of the system that this is built on
	set(WITHOUT_ALSA ON CACHE BOOL "Disable ALSA Audio")
	set(WITHOUT_PORTAUDIO ON CACHE BOOL "Disable PortAudio Audio")
	set(WITHOUT_PULSEAUDIO ON CACHE BOOL "Disable PulseAudio Audio")
	set(CMAKE_DISABLE_FIND_PACKAGE_Curses ON)
	add_link_options(-static)
endif()
if(MSVC)
	# Next to its data files, with no DLLs to install
	set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}$<0:>)
	set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
	if(CMAKE_SIZEOF_VOID_P EQUAL 4)
		add_compile_options(/arch:IA32)
	endif()
endif()

# xsdk_libs(<target> <directory in src>...)
function(xsdk_libs TARGET)
	foreach(DIR IN LISTS ARGN)
		string(REPLACE conio ciolib LIB ${DIR})
		if(NOT TARGET ${LIB})
			add_subdirectory(${SRC_ROOT}/${DIR} ${CMAKE_BINARY_DIR}/${LIB} EXCLUDE_FROM_ALL)
		endif()
		target_link_libraries(${TARGET} PRIVATE ${LIB})
		target_include_directories(${TARGET} PRIVATE ${SRC_ROOT}/${DIR})
	endforeach()
	target_include_directories(${TARGET} PRIVATE ${CMAKE_CURRENT_FUNCTION_LIST_DIR})
	target_compile_definitions(${TARGET} PRIVATE USE_XPDEV)
endfunction()
