cmake_minimum_required(VERSION 3.16)

project(XPDevTests C)

include(../../build/SynchronetMacros.cmake)

# From the makefile
separate_arguments(MAKE_C_FLAGS UNIX_COMMAND "${MAKE_C_FLAGS}")
add_compile_options(${MAKE_C_FLAGS})

if(WIN32)
	# SDL renames main()
	set(WITHOUT_SDL_AUDIO ON CACHE BOOL "Disable SDL Audio")
endif()

foreach(NAME wraptest mixertest sopenfile lockfile showlocks xptime)
	add_executable(${NAME} ../${NAME}.c)
	double_require_libs(${NAME} xpdev)
endforeach()

# The test is part of xpprintf.c, so it can't link with the library's copy
add_executable(xpprintf_test ../xpprintf.c)
target_compile_definitions(xpprintf_test PRIVATE XP_PRINTF_TEST
	$<TARGET_PROPERTY:xpdev,INTERFACE_COMPILE_DEFINITIONS>)
target_include_directories(xpprintf_test PRIVATE
	$<TARGET_PROPERTY:xpdev,INTERFACE_INCLUDE_DIRECTORIES>)
if(NOT MSVC)
	target_link_libraries(xpprintf_test m)
endif()
