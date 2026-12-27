# Builds with CMakeLists.txt
#
# usage: make		(build the test programs)
#        make test	(build them and run the automated one)

SRC_ROOT = ../..
include $(SRC_ROOT)/build/Common.gmake

.DEFAULT_GOAL := all
.PHONY: all

CMAKE_PROGRAMS := wraptest mixertest sopenfile lockfile showlocks xptime xpprintf_test
include $(SRC_ROOT)/build/cmake.gmake

# mixertest is headless and self-checking (nonzero exit == failure); wraptest
# is interactive. CI sets VALGRIND to a valgrind command line where it exists.
.PHONY: test
test: all
	$(VALGRIND) $(EXEODIR)/mixertest$(EXEFILE)
