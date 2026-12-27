# cmake.mk

# Builds with CMakeLists.txt. Included by GNUmakefile.

CMAKE		?= cmake
CMAKE_ODIR	:= $(CCPRE).$(machine).cmake.$(BUILDPATH)

###########################################################################
# Goals: one run of the CMake-generated makefile builds all of them, since
# two at once (with -j) would write the same files
###########################################################################

# These have rules here. Any other goal is a CMake target, lib<target>, or the
# path of a program.
MAKE_GOALS := help gitinfo clean clean-commands depend install symlinks setcap jsdocs \
	js botan xpdev xpdev-mt smblib encode hash uifc uifc-mt ciolib-mt sftp-mt \
	%.h %.c
CMAKE_TARGETS := $(sort all $(filter-out $(MAKE_GOALS),$(MAKECMDGOALS)))
CMAKE_GOALS := $(patsubst lib%,%,$(patsubst sbbs,sbbscon,\
	$(patsubst $(EXEODIR)/%$(EXEFILE),%,$(filter $(CMAKE_TARGETS),$(MAKECMDGOALS)))))
ifneq ($(filter jsdocs,$(MAKECMDGOALS)),)
 CMAKE_GOALS += $(if $(JSDOCDUMP),jsdocdump jsexec)
endif
ifneq ($(if $(MAKECMDGOALS),$(filter install symlinks setcap,$(MAKECMDGOALS)),all),)
 CMAKE_GOALS += all
endif

.PHONY: $(CMAKE_TARGETS) gitinfo cmake-build
$(CMAKE_TARGETS): cmake-build

gitinfo: $(GIT_INFO)

# The makefiles of older commits write the same programs, without CMake, and
# record how in .*.cmd. When they were last to, have CMake link its own.
LINK_RECORDS = $(addsuffix $(EXEODIR),./ scfg/ syncview/ uedit/ umonitor/ $(addsuffix /,$(wildcard gtk*))) $(LIBODIR)

# A goal can be new to CMakeLists.txt, and so not in CMake's Makefile yet
cmake-build: $(CMAKE_ODIR)/Makefile
	$(QUIET)records=`find $(LINK_RECORDS) -name '.*.cmd' -size +0 2>/dev/null`; \
	if [ -n "$$records" ]; then \
		for f in $$records; do : > $$f; done; \
		find $(CMAKE_ODIR) -name link.txt -exec touch {} +; \
	fi
	$(QUIET)$(MAKE) --no-print-directory -C $(CMAKE_ODIR) cmake_check_build_system
	$(QUIET)$(MAKE) --no-print-directory -C $(CMAKE_ODIR) $(sort $(CMAKE_GOALS))

# For jsdocs
$(JSDOCDUMP) $(JSEXEC): cmake-build
	@test -f $@

# CMake's own clean deletes the programs and libraries, but keeps its cache.
# That has the paths of tools (e.g. gmake), which can be wrong after the tree
# is copied to another system or the tools change, so delete it all (issue #1592)
.PHONY: cmake-clean
clean: cmake-clean
cmake-clean:
	@echo Cleaning $(CMAKE_ODIR)/
	$(QUIET)if [ -f $(CMAKE_ODIR)/Makefile ]; then \
		$(MAKE) --no-print-directory -C $(CMAKE_ODIR) clean || true; \
	fi
	@echo Deleting $(CMAKE_ODIR)/
	$(QUIET)rm -rf $(CMAKE_ODIR)

###########################################################################
# Configuration: done again, ignoring the cached one, when an option changes
###########################################################################

cmake_on	= $(if $($(1)),-D$(2)=ON)

# CC and CXX can include a launcher, as in "ccache cc"
cmake_compiler = $(if $(word 2,$(2)),-DCMAKE_$(1)_COMPILER_LAUNCHER=$(firstword $(2)),-UCMAKE_$(1)_COMPILER_LAUNCHER) \
	-DCMAKE_$(1)_COMPILER=$(lastword $(2))

# The absolute library search paths are for setcap: a program with capabilities
# ignores those using $ORIGIN.
ifdef win
 CMAKE_RPATH :=
else ifeq ($(os),darwin)
 CMAKE_RPATH := @executable_path;@executable_path/../$(LIBODIR)
else
 CMAKE_RPATH := $$ORIGIN;$$ORIGIN/../$(LIBODIR)
 ifndef NO_ABSOLUTE_RPATH
  CMAKE_RPATH := $(if $(SBBSDIR),$(SBBSDIR)/exec;)$(PWD)/$(LIBODIR);$(CMAKE_RPATH)
 endif
 CMAKE_LDFLAGS := -Wl,-z,origin,--enable-new-dtags
endif
CMAKE_LDFLAGS := $(strip $(OPTION_LDFLAGS) $(CMAKE_LDFLAGS))

ifdef win
 include $(SRC_ROOT)/build/CMakeSubproject.gmake
 CMAKE_TOOLCHAIN := $(CMAKE_SUBPROJECT_TOOLCHAIN_ARGS)
else
 CMAKE_TOOLCHAIN := $(call cmake_compiler,C,$(CC)) $(call cmake_compiler,CXX,$(CXX))
endif

CMAKE_ARGS := -DCMAKE_BUILD_TYPE=$(if $(DEBUG),Debug,Release) $(CMAKE_TOOLCHAIN) \
	'-DSBBS_C_FLAGS=$(strip $(OPTION_CFLAGS) $(CCFLAGS))' \
	'-DSBBS_CXX_FLAGS=$(strip $(OPTION_CFLAGS) $(CXXFLAGS))' \
	'-DCMAKE_EXE_LINKER_FLAGS=$(CMAKE_LDFLAGS)' \
	'-DCMAKE_SHARED_LINKER_FLAGS=$(CMAKE_LDFLAGS)' \
	-DSBBS_EXE_DIR=$(EXEODIR) -DSBBS_LIB_DIR=$(LIBODIR) '-DSBBS_RPATH=$(CMAKE_RPATH)' \
	-DCRYPTO_BACKEND=$(CRYPTO_BACKEND) -DXP_CRYPTO_BACKEND=$(XP_CRYPTO_BACKEND) \
	$(call cmake_on,WITHOUT_CRYPTO,WITHOUT_CRYPTO) \
	$(call cmake_on,WITHOUT_DEUCESSH,WITHOUT_DEUCESSH) \
	$(call cmake_on,WITHOUT_MOSQUITTO,WITHOUT_MOSQUITTO) \
	$(call cmake_on,WITHOUT_SQLITE,WITHOUT_SQLITE) \
	$(call cmake_on,WITHOUT_SDL,WITHOUT_SDL) \
	$(call cmake_on,WITHOUT_QUARTZ,WITHOUT_QUARTZ) \
	$(call cmake_on,WITHOUT_WAYLAND,WITHOUT_WAYLAND) \
	$(call cmake_on,NO_X,WITHOUT_X11) \
	$(call cmake_on,BUILD_JSDOCS,BUILD_JSDOCS) \
	$(call cmake_on,MACOS_PORTABLE,MACOS_PORTABLE) \
	$(if $(FAT),'-DCMAKE_OSX_ARCHITECTURES=x86_64;arm64') \
	$(if $(WITH_RETRO),-DWITHOUT_RETRO=OFF) \
	$(if $(PREFIX),-DSBBS_PREFIX=$(PREFIX)) \
	$(if $(MIN_MAC_OSX_VERSION),-DCMAKE_OSX_DEPLOYMENT_TARGET=$(MIN_MAC_OSX_VERSION)) \
	$(if $(CODESIGN_IDENTITY),'-DSBBS_CODESIGN_IDENTITY=$(CODESIGN_IDENTITY)' \
		'-DSBBS_CODESIGN_FLAGS=$(CODESIGN_FLAGS)')

ifdef JS_DEPS # Built in 3rdp
 CMAKE_JS_LIB := $(abspath $(JS_IDIR))/lib/libmozjs185-1.0.a
 CMAKE_JS_INCLUDE := $(abspath $(JSINCLUDE))
else
 CMAKE_JS_LIB := $(firstword $(if $(JSLIBDIR),$(wildcard \
	$(addprefix $(JSLIBDIR)/lib$(JSLIB),.so .dylib .a))) $(JSLIB))
 CMAKE_JS_INCLUDE := $(JSINCLUDE)
endif
# With a type, so that CMake doesn't take a library name for a relative path
CMAKE_ARGS += -DSBBS_JS_LIBRARY:STRING=$(CMAKE_JS_LIB) \
	-DSBBS_JS_INCLUDE_DIR:STRING=$(CMAKE_JS_INCLUDE)

ifdef OPTION_NSPRINCLUDE
 CMAKE_ARGS += -DNSPR_INCLUDE_DIR=$(OPTION_NSPRINCLUDE)
endif
ifdef OPTION_NSPRDIR
 CMAKE_ARGS += -DCMAKE_LIBRARY_PATH=$(OPTION_NSPRDIR)
endif
CMAKE_PREFIXES := $(if $(OPTION_SDL_CONFIG),$(shell $(OPTION_SDL_CONFIG) --prefix)) $(OPTION_X_PATH)
ifneq ($(strip $(CMAKE_PREFIXES)),)
 empty :=
 CMAKE_ARGS += '-DCMAKE_PREFIX_PATH=$(subst $(empty) ,;,$(strip $(CMAKE_PREFIXES)))'
endif

# PKG_CONFIG_PATH is how CMake finds the Botan built in 3rdp (see botan.gmake)
# CMake needs some of the CMAKE_* variables that it keeps in the cache itself,
# so forget only the others, and those set here
# For Windows, that's the only package to find: others are for this system
CMAKE_CONFIGURE = PKG_CONFIG_PATH='$(PKG_CONFIG_PATH)' \
	$(if $(win),PKG_CONFIG_LIBDIR='$(PKG_CONFIG_PATH)') $(CMAKE) \
	-U '[^C]*' -U 'C[^M]*' -UCMAKE_LIBRARY_PATH -UCMAKE_PREFIX_PATH \
	-UCMAKE_OSX_DEPLOYMENT_TARGET -UCMAKE_OSX_ARCHITECTURES -S . -B $(CMAKE_ODIR) -G 'Unix Makefiles' $(CMAKE_ARGS)

# CMake can't change compilers without losing the other options
CMAKE_CC := $(lastword $(CC)) $(lastword $(CXX))
CMAKE_COMPILERS := $(CMAKE_ODIR)/compilers
CMAKE_OLD_CC := $(shell cat $(CMAKE_COMPILERS) 2>/dev/null)
ifneq ($(and $(strip $(CMAKE_GOALS)),$(CMAKE_OLD_CC)),)
 ifneq ($(CMAKE_OLD_CC),$(CMAKE_CC))
  $(error $(CMAKE_ODIR) was built with $(CMAKE_OLD_CC): delete it to build with $(CMAKE_CC))
 endif
endif

$(CMAKE_ODIR)/Makefile: $(call command_prereq,$(CMAKE_ODIR)/Makefile,$(CMAKE_CONFIGURE)) \
		| $(if $(win),,$(JS_DEPS)) $(if $(USE_VENDORED_BOTAN),botan)
	$(QUIET)mkdir -p $(CMAKE_ODIR)
	$(QUIET)echo $(CMAKE_CC) > $(CMAKE_COMPILERS)
	$(invalidate_command)
	$(QUIET)$(CMAKE_CONFIGURE)
	$(call save_command,$(CMAKE_CONFIGURE))

###########################################################################
# Generated source files, in the official source tree
###########################################################################

ifdef SBBS_OFFICIAL
ifdef SBBSCTRL
# GNUmakefile has the rule for these, which uses this textgen
cmake-build: text.h text_id.c text_defaults.c
$(EXEODIR)/textgen: textgen.c getctrl.c str_util.c | $(CMAKE_ODIR)/Makefile
	$(QUIET)$(MAKE) --no-print-directory -C $(CMAKE_ODIR) textgen
	@touch $@
endif
cmake-build: scfg/scfgindex.h
scfg/scfgindex.h: $(filter-out scfg/scfgsrch.c,$(wildcard scfg/scfg*.c)) scfg/gen_option_index.py
	@echo Regenerating $@
	$(QUIET)cd scfg && python3 gen_option_index.py
endif
