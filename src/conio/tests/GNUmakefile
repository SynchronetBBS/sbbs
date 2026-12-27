# Builds with CMakeLists.txt
#
# usage: make		(build the test programs)
#        make test	(build them and run the automated one)

SRC_ROOT = ../..
include $(SRC_ROOT)/build/Common.gmake

.DEFAULT_GOAL := all
.PHONY: all

CMAKE_PROGRAMS := cterm_test quittest scale_spinner
include $(SRC_ROOT)/build/cmake.gmake

.PHONY: test
test: all
	cd $(CMAKE_ODIR) && ctest --output-on-failure
