# Builds with CMakeLists.txt

SRC_ROOT	?= ../../src
include $(SRC_ROOT)/build/Common.gmake

.DEFAULT_GOAL	:= all
.PHONY: all

CMAKE_PROGRAMS	:= dpoker dpconfig
CMAKE_ARGS	= -DSRC_ROOT=$(abspath $(SRC_ROOT)) \
	$(if $(USE_SDL),,-DWITHOUT_SDL=ON) \
	$(if $(NO_X),-DWITHOUT_X11=ON)
include $(SRC_ROOT)/build/cmake.gmake
