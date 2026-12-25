cmake_minimum_required(VERSION 3.11)

project(SMBLib C)

set(SOURCE
	smbadd.c
	smballoc.c
	smbdump.c
	smbfile.c
	smbhash.c
	smblib.c
	smbstr.c
	smbtxt.c
)

add_library(smblib OBJECT ${SOURCE})
target_include_directories(smblib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(smblib encode hash xpdev)
