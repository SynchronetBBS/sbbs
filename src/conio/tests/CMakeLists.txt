cmake_minimum_required(VERSION 3.16)

project(CIOLibTests C)

include(../../build/SynchronetMacros.cmake)
enable_testing()

# From the makefile
separate_arguments(MAKE_C_FLAGS UNIX_COMMAND "${MAKE_C_FLAGS}")
add_compile_options(${MAKE_C_FLAGS})

if(APPLE)
	# cterm_test uses SDL, and ciolib can't have both
	set(WITHOUT_QUARTZ ON CACHE BOOL "Disable Quartz video support")
endif()

# ciolib's CMakeLists.txt has the others
add_executable(quittest ../quittest.c)
double_require_libs(quittest ciolib encode hash xpdev)
