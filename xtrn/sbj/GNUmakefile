# Builds with CMakeLists.txt

SRC_ROOT	?= ../../src
include $(SRC_ROOT)/build/Common.gmake

.DEFAULT_GOAL	:= all
.PHONY: all

CMAKE_PROGRAMS	:= sbj sbjclean
CMAKE_ARGS	= -DSRC_ROOT=$(abspath $(SRC_ROOT))
include $(SRC_ROOT)/build/cmake.gmake
