# Builds with CMakeLists.txt
#
# usage: make		(build the tests)
#        make test	(build and run them)

SRC_ROOT = ../..
include $(SRC_ROOT)/build/Common.gmake

.DEFAULT_GOAL := all
.PHONY: all

CMAKE_PROGRAMS := smballoctest smbfilenametest smbfiletest smbgetidxtest smbidxtest smbupdatetest
include $(SRC_ROOT)/build/cmake.gmake

.PHONY: test
test: all
	cd $(CMAKE_ODIR) && ctest --output-on-failure
