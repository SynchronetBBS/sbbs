cmake_minimum_required(VERSION 3.16)

project(SMBLibTests C)

include(../../build/SynchronetMacros.cmake)
enable_testing()

# From the makefile
separate_arguments(MAKE_C_FLAGS UNIX_COMMAND "${MAKE_C_FLAGS}")
add_compile_options(${MAKE_C_FLAGS})

foreach(NAME smballoctest smbfilenametest smbfiletest smbgetidxtest smbidxtest smbupdatetest)
	add_executable(${NAME} ${NAME}.c ../../cutest/CuTest.c)
	target_include_directories(${NAME} PRIVATE ../../cutest)
	double_require_libs(${NAME} encode hash xpdev)
	# They use assert()
	target_compile_options(${NAME} PRIVATE -UNDEBUG)
	# In its own directory, where it writes a message base
	add_test(NAME ${NAME} COMMAND ${NAME} WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
	if(NOT NAME STREQUAL smbgetidxtest)
		double_require_libs(${NAME} smblib)
	endif()
endforeach()

# It includes smblib.c itself, to wrap filelength()
get_target_property(SOURCES smblib SOURCES)
list(REMOVE_ITEM SOURCES smblib.c)
list(TRANSFORM SOURCES PREPEND ../)
target_sources(smbgetidxtest PRIVATE ${SOURCES})
target_include_directories(smbgetidxtest PRIVATE ..)
