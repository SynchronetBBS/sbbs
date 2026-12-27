# GNUmakefile

#########################################################################
# Makefile for Synchronet BBS for Unix									#
# For use with GNU make and CMake (see cmake.mk)						#
# @format.tab-size 4, @format.use-tabs true								#
#																		#
# gcc: gmake															#
#																		#
# Optional build targets: dlls, utils, all (default)					#
#########################################################################

PWD	:=	$(shell /bin/pwd)
SRC_ROOT	?=	${PWD}/..
include $(SRC_ROOT)/build/Common.gmake
ifndef BUILD_DEPENDS # CMake tracks them itself
include cmake.mk
endif

help:
	@echo "Synchronet build targets (multiple may be specified):"
	@echo " 'all'         Build all libraries, utilities, and sbbs (the default)"
	@echo " 'gitinfo'     Build GIT branch and hash information (header) files only"
	@echo " 'utils'       Build console/TUI sysop utilities"
	@echo " 'gtkutils'    Build graphical (GTK-based) sysop utilities"
ifeq ($(os), linux)
	@echo " 'setcap'      Set port bind capabilities (on Linux only, or use systemd)"
endif
	@echo
	@echo "Additional/sub-build targets (multiple may be specified):"
	@echo " 'sexyz', 'scfg', 'uedit', 'umonitor', 'syncview', 'jsdoor'"
	@echo
	@echo "Synchronet install/update targets (choose one):"
	@echo " 'symlinks'    Update symbolic links in sbbs/exec directory (recommended)"
	@echo " 'install'     Copy output executable/library files to sbbs/exec directory"
	@echo " (these targets require either SBBSCTRL or SBBSEXEC environment variable set)"
	@echo " A program whose sbbs/exec file is a link to unixstub.sh goes in sbbs/exec/<os>-<arch>"
	@echo " 'UNIXSTUB=1'  Put every program there, behind a link to unixstub.sh (an exec"
	@echo "               directory shared by *nix hosts of different OSes/architectures);"
	@echo "               needed only once: a program new to sbbs/exec then gets a link too"
	@echo
	@echo "Clean-up targets (beware use with symlinked exec/* files)"
	@echo " 'clean'       Delete output files (see also ../cleanall.sh)"
	@echo
	@echo "Options (may be set persistently in ../build/localdefs.mk):"
	@echo " 'GIT=NO'      Don't require Git repository to (re)build Git info .h files"
	@echo " 'DEBUG=1'     Build output files with debug information"
	@echo " 'RELEASE=1'   Build output files withOUT debug information"
	@echo " 'BUILD_JSDOCS=1' Compile in the JS documentation tables and build jsdocdump;"
	@echo "                 'make jsdocs' then regenerates ../../docs/jsobjs.{json,html,md}"
	@echo " 'JSLIB=x'     Specify an alternate path to libmozjs[185].so"
	@echo " 'JSINCLUDE=x' Specify an alternate Mozilla JS library header path"

ifdef BUILD_JSDOCS
# Regenerate docs/jsobjs.{json,html,md} from this build's JS documentation tables
JSDOCS_DOCS_DIR	:=	$(abspath $(SRC_ROOT)/../docs)
JSDOCS_EXEC_DIR	:=	$(abspath $(SRC_ROOT)/../exec)
.PHONY: jsdocs
jsdocs: $(JSDOCDUMP) $(JSEXEC)
	@echo Generating $(JSDOCS_DOCS_DIR)/jsobjs.{json,html,md}
	$(QUIET)$(JSDOCDUMP) -i 1 -o $(JSDOCS_DOCS_DIR)/jsobjs.json
	$(QUIET)$(JSEXEC) -n $(JSDOCS_EXEC_DIR)/jsobjs_html.js $(JSDOCS_DOCS_DIR)/jsobjs.json $(JSDOCS_DOCS_DIR)/jsobjs.html
	$(QUIET)$(JSEXEC) -n $(JSDOCS_EXEC_DIR)/jsobjs_md.js $(JSDOCS_DOCS_DIR)/jsobjs.json $(JSDOCS_DOCS_DIR)/jsobjs.md
else
.PHONY: jsdocs
jsdocs:
	@echo "'jsdocs' needs BUILD_JSDOCS=1"; false
endif

ifdef SBBS_OFFICIAL
ifdef SBBSCTRL

# One textgen invocation produces all three source files. Stage them so
# editing a default string doesn't recompile every user of text.h.
TEXT_SOURCES := text.h text_id.c text_defaults.c
TEXT_STAMP := $(SRCODIR)/textgen.stamp
TEXTGEN_COMMAND := cd $(SRCODIR) && ../$(EXEODIR)/textgen "$(abspath $(SBBSCTRL))" "$(abspath $(SBBSEXEC))"
TEXT_OUTPUTS := $(TEXT_SOURCES) $(SBBSEXEC)/load/text.js
ifneq ($(filter-out $(wildcard $(TEXT_OUTPUTS)),$(TEXT_OUTPUTS)),)
$(TEXT_STAMP): FORCE
endif
$(TEXT_STAMP): $(SBBSCTRL)/text.dat $(EXEODIR)/textgen $(call command_prereq,$(TEXT_STAMP),$(TEXTGEN_COMMAND)) | $(SRCODIR)
	$(invalidate_command)
	$(QUIET)$(TEXTGEN_COMMAND)
	$(QUIET)for f in $(TEXT_SOURCES); do \
		cmp -s $(SRCODIR)/$$f $$f || mv $(SRCODIR)/$$f $$f || exit 1; \
	done
	$(QUIET)touch $@
	$(call save_command,$(TEXTGEN_COMMAND))

$(TEXT_SOURCES): $(TEXT_STAMP)
	@test -f $@
endif
endif
