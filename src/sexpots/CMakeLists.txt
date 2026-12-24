project (SExPOTS C)

cmake_minimum_required(VERSION 2.8.11)

INCLUDE(../build/SynchronetMacros.cmake)
INCLUDE (CheckIncludeFiles)

set(SOURCE
	../sbbs3/telnet.c
	callout.c
	sexpots.c
)

add_executable(sexpots ${SOURCE})
require_libs(sexpots xpdev comio)

target_include_directories(sexpots PRIVATE ../sbbs3)

# Optional MQTT support (publishes line state, caller and log to a broker)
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
