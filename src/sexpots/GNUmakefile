# Builds with CMakeLists.txt

SRC_ROOT        = ..
include ${SRC_ROOT}/build/Common.gmake
include ${SRC_ROOT}/build/CMakeSubproject.gmake

CMAKE		?= cmake
CMAKE_ODIR	:= $(CCPRE).$(machine).cmake.$(BUILDPATH)
SEXPOTS		:= $(EXEODIR)/sexpots$(EXEFILE)

ifndef win
 # CC and CXX can include a launcher, as in "ccache cc"
 cmake_compiler = $(if $(word 2,$(2)),-DCMAKE_$(1)_COMPILER_LAUNCHER=$(firstword $(2)),-UCMAKE_$(1)_COMPILER_LAUNCHER) \
	-DCMAKE_$(1)_COMPILER=$(lastword $(2))
 CMAKE_COMPILER := $(call cmake_compiler,C,$(CC)) $(call cmake_compiler,CXX,$(CXX))
endif

# PKG_CONFIG_PATH and Botan_ROOT are how CMake finds the Botan built in 3rdp.
# For Windows, that's the only package to find: others are for this system.
CMAKE_CONFIGURE = PKG_CONFIG_PATH='$(PKG_CONFIG_PATH)' \
	$(if $(win),PKG_CONFIG_LIBDIR='$(PKG_CONFIG_PATH)') $(CMAKE) \
	-U '[^C]*' -S . -B $(CMAKE_ODIR) -G 'Unix Makefiles' \
	-DCMAKE_BUILD_TYPE=$(if $(DEBUG),Debug,Release) \
	$(CMAKE_COMPILER) $(CMAKE_SUBPROJECT_TOOLCHAIN_ARGS) \
	'-DSEXPOTS_C_FLAGS=$(strip $(OPTION_CFLAGS) $(CCFLAGS))' \
	'-DCMAKE_EXE_LINKER_FLAGS=$(OPTION_LDFLAGS)' \
	-DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$(CURDIR)/$(EXEODIR) \
	-DCRYPTO_BACKEND=$(CRYPTO_BACKEND) \
	$(if $(USE_VENDORED_BOTAN),-DBotan_ROOT=$(abspath $(BOTAN_IDIR))) \
	$(if $(filter 1,$(WITH_DMODEM)),-DWITH_DMODEM=ON) \
	$(if $(WITHOUT_MOSQUITTO),-DWITHOUT_MOSQUITTO=ON)

$(CMAKE_ODIR)/Makefile: $(call command_prereq,$(CMAKE_ODIR)/Makefile,$(CMAKE_CONFIGURE)) \
		| $(if $(filter 1,$(WITH_DMODEM)),$(if $(USE_VENDORED_BOTAN),botan))
	$(QUIET)mkdir -p $(CMAKE_ODIR)
	$(invalidate_command)
	$(QUIET)$(CMAKE_CONFIGURE)
	$(call save_command,$(CMAKE_CONFIGURE))

.PHONY: sexpots embed_cat test_callout_serial
sexpots embed_cat test_callout_serial: $(CMAKE_ODIR)/Makefile
	$(QUIET)$(MAKE) --no-print-directory -C $(CMAKE_ODIR) $@

# One at a time (with -j): they'd write the same files
embed_cat test_callout_serial: | sexpots

.PHONY: cmake-clean
clean: cmake-clean
cmake-clean:
	@echo Deleting $(CMAKE_ODIR)/
	$(QUIET)rm -rf $(CMAKE_ODIR)

ifeq ($(WITH_DMODEM),1)
 .PHONY: test-sip test-callout
 test-sip: sexpots embed_cat
	python3 test_sip.py $(SEXPOTS) $(CMAKE_ODIR)/embed_cat
 test-callout: sexpots embed_cat
	python3 -B test_callout.py $(SEXPOTS) $(CMAKE_ODIR)/embed_cat
endif

# Unix pseudo-terminal tests
ifndef win
 .PHONY: test-callout-serial
 test-callout-serial: test_callout_serial
	python3 -B test_callout_serial.py $(CMAKE_ODIR)/test_callout_serial
endif
