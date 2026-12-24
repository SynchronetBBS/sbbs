# GNUmakefile

#########################################################################
# Makefile for Synchronet BBS for Unix									#
# For use with GNU make and GNU C Compiler or Borland Kylix C++			#
# @format.tab-size 4, @format.use-tabs true								#
#																		#
# gcc: gmake															#
# Borland (still in testing/debuging stage): gmake bcc=1				#
#																		#
# Optional build targets: dlls, utils, all (default)					#
#########################################################################

PWD	:=	$(shell /bin/pwd)
SRC_ROOT	?=	${PWD}/..
include $(SRC_ROOT)/build/Common.gmake
include extdeps.mk
include xptls.mk

# SCFG links the same archive as libsbbs. Finish it before the recursive
# make so parallel builds never run CMake twice in the same build directory.
scfg: | $(BUILD_INFO_OBJ) $(XPTLS_LIB)
	$(MAKE) -C scfg $(addprefix -o ,$(UI_DEPS)) \
		BUILD_INFO_OBJ="$(abspath $(BUILD_INFO_OBJ))" PARENT_XPTLS_LIB="$(abspath $(XPTLS_LIB))"

ifdef WITHOUT_DEUCESSH
CFLAGS += -DWITHOUT_DEUCESSH
else
DSSH_BUILD := $(3RDPODIR)/deucessh-$(DEUCESSH_BACKEND)$(SBBS_BOTAN_SUFFIX)-build
DSSH_LIB := $(DSSH_BUILD)/libdeucessh.a
DSSH_SYSTEM_LIBS = $(filter-out %/libdeucessh.a,$(shell PKG_CONFIG_PATH="$(PKG_CONFIG_PATH)" pkg-config --libs $(DSSH_BUILD)/deucessh-static.pc))

.PHONY: deucessh
deucessh:
	@PKG_CONFIG_PATH="$(PKG_CONFIG_PATH)" cmake -S $(SRC_ROOT)/ssh -B $(DSSH_BUILD) \
	    -DCMAKE_BUILD_TYPE=Release -DDEUCESSH_CRYPTO_BACKEND=$(DEUCESSH_BACKEND) \
	    -DDEUCESSH_BUILD_TESTS=OFF -DDEUCESSH_BUILD_SHARED=OFF \
	    -DCMAKE_POSITION_INDEPENDENT_CODE=ON $(CMAKE_SUBPROJECT_TOOLCHAIN_ARGS)
	cmake --build $(DSSH_BUILD) --target deucessh_static
ifdef USE_VENDORED_BOTAN
deucessh: botan
endif
$(DSSH_LIB): deucessh
	@test -f $@
endif

DSSH_SELECTION := $(MTOBJODIR)/deucessh-selection
$(DSSH_SELECTION): FORCE | $(MTOBJODIR)
	@echo "$(DSSH_LIB)" | cmp -s - $@ || echo "$(DSSH_LIB)" > $@
$(MTOBJODIR)/ssh_legacy$(OFILE): CFLAGS += -I$(SRC_ROOT)/ssh
$(MTOBJODIR)/ssh_legacy$(OFILE) $(MTOBJODIR)/ssh_node$(OFILE) $(MTOBJODIR)/terminal_ssh$(OFILE) $(MTOBJODIR)/ver$(OFILE): $(DSSH_SELECTION)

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
	@echo " 'sexyz', 'scfg', 'uedit', 'umonitor', 'jsdoor'"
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

UTIL_LDFLAGS	:=	$(LDFLAGS)
UTIL_LDFLAGS	+=	$(SMBLIB_LDFLAGS) $(UIFC-MT_LDFLAGS) $(CIOLIB-MT_LDFLAGS) $(XPDEV_LDFLAGS) $(ENCODE_LDFLAGS)
CONSOLE_LDFLAGS	+=	$(LDFLAGS) $(SMBLIB_LDFLAGS) $(XPDEV_LDFLAGS)
UTIL_LIBS	+=	$(HASH_LIBS)

ifndef win
 ifndef bcc
  ifneq ($(os),sunos)
   LDFLAGS	+=	-lutil
  endif
 endif
endif

ifeq ($(os),sunos)    # Solaris
 LDFLAGS += -lnsl -lrt
 SBBS_LIBS	+=	-lkstat
endif

# So far, only QNX has sem_timedwait()
ifeq ($(os),qnx)
 LDFLAGS += -lsocket
endif

ifdef PREFIX
 CFLAGS += -DPREFIX=$(PREFIX)
endif

ifdef BUILD_JSDOCS
 CFLAGS += -DBUILD_JSDOCS
 SBBS_LIBS += ${UIFC-MT_LDFLAGS} ${UIFC-MT_LIBS} $(CIOLIB-MT_LDFLAGS) ${CIOLIB-MT_LIBS}
 OBJS += $(MTOBJODIR)/js_uifc$(OFILE) \
			$(MTOBJODIR)/js_conio$(OFILE) \
			$(MTOBJODIR)/jsdocreg$(OFILE)
 JSDOCDUMP = $(EXEODIR)/jsdocdump$(EXEFILE)
 JSDOCREG_TEST = $(EXEODIR)/jsdocreg_test$(EXEFILE)
 EXTRA_SBBS_DEPENDS += $(CIOLIB-MT) $(UIFCLIB-MT)
endif

ifeq ($(os),linux)
 SBBS_LIBS += -lutil
 ifeq ($(shell test -f /usr/include/sys/capability.h && echo "yes"),yes)
  CFLAGS += -DUSE_LINUX_CAPS
  CON_LIBS += -lcap
 endif
 ifeq ($(shell test -f /usr/include/systemd/sd-daemon.h && echo "yes"),yes)
  CFLAGS += -DUSE_SYSTEMD
  CON_LIBS += -lsystemd
 endif
endif
ifndef WITHOUT_MOSQUITTO
 ifneq ($(os), win32)
  ifeq ($(shell pkg-config 'libmosquitto >= 1.6.9' --exists && echo "yes"),yes)
   CFLAGS += -DUSE_MOSQUITTO
   CFLAGS += $(shell pkg-config libmosquitto --cflags)
   MOSQUITTO_LIBS := $(shell pkg-config libmosquitto --libs)
   CON_LIBS += $(MOSQUITTO_LIBS)
   JS_LIBS += $(MOSQUITTO_LIBS)
  endif
 endif
endif
ifndef WITHOUT_SQLITE
 ifeq ($(shell pkg-config sqlite3 --exists && echo "yes"),yes)
  CFLAGS += -DUSE_SQLITE
  CFLAGS += $(shell pkg-config sqlite3 --cflags)
  SQLITE_LIBS := $(shell pkg-config sqlite3 --libs)
  JS_LIBS += $(SQLITE_LIBS)
 endif
endif
ifeq ($(shell pkg-config libarchive --exists && echo "yes"),yes)
 CFLAGS += $(shell pkg-config libarchive --cflags)
 FILE_LIBS	:= $(shell pkg-config libarchive --libs)
else
 ifeq ($(os), darwin)
  ifeq ($(shell test -d /opt/homebrew/opt/libarchive/include && echo "yes"),yes)
    CFLAGS += -I/opt/homebrew/opt/libarchive/include -I/opt/homebrew/include
    LDFLAGS += -L/opt/homebrew/opt/libarchive/lib -I/opt/homebrew/lib
  else
    ifeq ($(shell test -d /usr/local/opt/libarchive/include && echo "yes"),yes)
      CFLAGS += -I/usr/local/opt/libarchive/include -I/opt/local/include
      LDFLAGS += -L/usr/local/opt/libarchive/lib -I/opt/local/lib
    endif
  endif
 endif
 FILE_LIBS	= -larchive
endif

# Header dependencies don't record changes to -D options. Track the effective
# defines after package detection, keeping the timestamp on unchanged builds.
SQLITE_SELECTION := $(MTOBJODIR)/USE_SQLITE
MOSQUITTO_SELECTION := $(MTOBJODIR)/USE_MOSQUITTO
JSDOCS_SELECTION := $(MTOBJODIR)/BUILD_JSDOCS
$(SQLITE_SELECTION) $(MOSQUITTO_SELECTION) $(JSDOCS_SELECTION): FORCE | $(MTOBJODIR)
	@flag="$(filter -D$(@F),$(CFLAGS))"; echo "$$flag" | cmp -s - $@ || echo "$$flag" > $@

$(addprefix $(MTOBJODIR)/,$(addsuffix $(OFILE),js_sqlite jsdoor main services door-js_sqlite door-jsdoor)): $(SQLITE_SELECTION)
$(addprefix $(MTOBJODIR)/,$(addsuffix $(OFILE),mqtt js_mqtt ver)): $(MOSQUITTO_SELECTION)

# The documentation tables and jsSyncPropertySpec layout change together.
# The separate door-* objects always compile with -UBUILD_JSDOCS.
JSDOCS_SOURCES := $(filter-out js_request.cpp js_rtpool.cpp js_sprintf.cpp,$(wildcard js_*.cpp)) \
	jsdocdump.cpp jsdocreg.cpp jsdocreg_test.cpp jsdoor.cpp jsexec.cpp \
	mailsrvr.cpp main.cpp services.cpp websrvr.cpp
$(patsubst %.cpp,$(MTOBJODIR)/%$(OFILE),$(JSDOCS_SOURCES)): $(JSDOCS_SELECTION)
$(JSDOOR): $(JSDOCS_SELECTION)

# These link lines also use the optional libraries directly.
$(SBBSCON): $(MOSQUITTO_SELECTION)
$(JSEXEC) $(JSDOOR) $(JSDOCDUMP) $(JSDOCREG_TEST): $(SQLITE_SELECTION) $(MOSQUITTO_SELECTION)

include sbbsdefs.mk
MT_CFLAGS	+=	$(SBBSDEFS) $(SFTP-MT_CFLAGS)

ifneq ($(os),darwin)
 ifndef NO_ABSOLUTE_RPATH
  ifdef SBBSDIR
   LIB_RPATH += -Wl,-rpath,$(SBBSDIR)/exec
  endif
  LIB_RPATH += -Wl,-rpath,$(PWD)/$(LIBODIR)
 endif
 LIB_RPATH += '-Wl,-rpath,$$ORIGIN,-rpath,$$ORIGIN/../$(LIBODIR),-z,origin,--enable-new-dtags'
endif

CON_LIBS	+= -lsbbs -lftpsrvr -lwebsrvr -lmailsrvr -lservices
ifeq ($(os),sunos)
 MKSHLIB		:=	/usr/ccs/bin/ld -G
 MKSHPPLIB		:=	/usr/ccs/bin/ld -G
 SHLIBOPTS	:=
else
 ifeq ($(os),darwin)
  SHLIBOPTS	=	-shared -install_name @rpath/`VAR=$@; echo $${VAR\#\#*/}`
 else
  SHLIBOPTS	:=	-shared
 endif
 MKSHLIB		:=	$(CC)
 MKSHPPLIB		:=	$(CXX)
endif
ifeq ($(os),darwin)
 LIB_RPATH := -Wl,$(RPATH),@executable_path,$(RPATH),@executable_path/../$(LIBODIR)
endif

CFLAGS	+=	$(JS_CFLAGS) $(UIFC-MT_CFLAGS) $(XPDEV-MT_CFLAGS) $(SMBLIB_CFLAGS) $(CIOLIB-MT_CFLAGS) $(ENCODE_CFLAGS) $(HASH_CFLAGS)
CFLAGS	+=	-I../comio
vpath %.c ../comio
ifeq ($(os), win32)
OBJS	+= $(MTOBJODIR)/comio_win32$(OFILE)
JSDOOR_OBJS	+= $(MTOBJODIR)/comio_win32$(OFILE)
else
OBJS	+= $(MTOBJODIR)/comio_nix$(OFILE)
JSDOOR_OBJS	+= $(MTOBJODIR)/comio_nix$(OFILE)
endif
LDFLAGS +=	$(UIFC-MT_LDFLAGS) $(XPDEV-MT_LDFLAGS) $(SMBLIB_LDFLAGS) $(ENCODE_LDFLAGS) $(HASH_LDFLAGS) $(CIOLIB-MT_LDFLAGS) $(JS_LDFLAGS) $(SFTP-MT_LDFLAGS)

# Link a single copy of the build stamp into each independently
# versioned binary. The console and jsdocdump read libsbbs's version.
CFLAGS += -DSBBS_BUILD_INFO_OBJECT
OBJS          += $(BUILD_INFO_OBJ)
MAIL_OBJS     += $(BUILD_INFO_OBJ)
WEB_OBJS      += $(BUILD_INFO_OBJ)
SERVICE_OBJS  += $(BUILD_INFO_OBJ)
JSEXEC_OBJS   += $(BUILD_INFO_OBJ)
JSDOOR_OBJS   += $(BUILD_INFO_OBJ)
FIXSMB_OBJS   += $(BUILD_INFO_OBJ)
CHKSMB_OBJS   += $(BUILD_INFO_OBJ)
SMBUTIL_OBJS  += $(BUILD_INFO_OBJ)
SBBSECHO_OBJS += $(BUILD_INFO_OBJ)
ECHOCFG_OBJS  += $(BUILD_INFO_OBJ)
SEXYZ_OBJS    += $(BUILD_INFO_OBJ)
TRASHMAN_OBJS += $(BUILD_INFO_OBJ)

# Synchronet BBS library
$(SBBS): $(DSSH_LIB) $(XPTLS_SELECTION) $(XPTLS_LIB) $(OBJS) $(LIBS) $(EXTRA_SBBS_DEPENDS) $(ENCODE_LIB) $(HASH_LIB) $(SFTPLIB-MT) | $(LIBODIR)
	@echo Linking $@
	$(QUIET)$(MKSHPPLIB) $(LDFLAGS) -o $@ $(OBJS) $(SBBS_LIBS) $(SMBLIB_LIBS) $(LIBS) $(SHLIBOPTS) $(JS_LIBS) $(DSSH_LIB) $(DSSH_SYSTEM_LIBS) $(XPTLS_LIB) $(XPTLS_LIBS) $(ENCODE_LIBS) $(HASH_LIBS) $(XPDEV-MT_LIBS) $(FILE_LIBS) $(SFTP-MT_LIBS)
ifeq ($(os), netbsd)
	paxctl +m $(SBBS)
endif

# FTP Server Link Rule
$(FTPSRVR): $(MTOBJODIR)/ftpsrvr.o $(BUILD_INFO_OBJ) $(XPTLS_SELECTION) $(XPTLS_LIB) | $(SBBS)
	@echo Linking $@
	$(QUIET)$(MKSHPPLIB) $(LDFLAGS) $(MTOBJODIR)/ftpsrvr.o $(BUILD_INFO_OBJ) $(SHLIBOPTS) $(LIB_RPATH) -o $@ -lsbbs $(XPTLS_LIB) $(XPTLS_LIBS) $(XPDEV-MT_LIBS)

# Mail Server Link Rule
$(MAILSRVR): $(MAIL_OBJS) $(XPTLS_SELECTION) $(XPTLS_LIB) $(ENCODE_LIB) | $(SBBS)
	@echo Linking $@
	$(QUIET)$(MKSHPPLIB) $(LDFLAGS) $(MAIL_OBJS) $(SHLIBOPTS) $(LIB_RPATH) -o $@ -lsbbs $(XPTLS_LIB) $(XPTLS_LIBS) $(ENCODE_LIBS) $(XPDEV-MT_LIBS)

# Web Server Link Rule
$(WEBSRVR): $(WEB_OBJS) $(XPTLS_SELECTION) $(XPTLS_LIB) | $(SBBS)
	@echo Linking $@
	$(QUIET)$(MKSHPPLIB) $(LDFLAGS) $(WEB_OBJS) $(SHLIBOPTS) $(LIB_RPATH) -o $@ $(ENCODE_LIBS) -lsbbs $(XPTLS_LIB) $(XPTLS_LIBS) $(XPDEV-MT_LIBS)

# Services Link Rule
$(SERVICES): $(SERVICE_OBJS) $(XPTLS_SELECTION) $(XPTLS_LIB) | $(SBBS)
	@echo Linking $@
	$(QUIET)$(MKSHPPLIB) $(LDFLAGS) $(SERVICE_OBJS) $(SHLIBOPTS) $(LIB_RPATH) -o $@ -lsbbs $(XPTLS_LIB) $(XPTLS_LIBS)

# Synchronet Console Build Rule
$(SBBSCON): $(CON_OBJS) | $(EXEODIR) $(SBBS) $(FTPSRVR) $(WEBSRVR) $(MAILSRVR) $(SERVICES)
	@echo Linking $@
	$(QUIET)$(CXX) $(LDFLAGS) $(MT_LDFLAGS) $(LIB_RPATH) -o $@ $(CON_OBJS) $(CON_LIBS) $(SMBLIB_LIBS) $(XPDEV-MT_LIBS)
	$(if $(CODESIGN),$(QUIET)$(CODESIGN))

# Baja Utility
$(BAJA): $(BAJA_OBJS) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(BAJA_OBJS) $(XPDEV_LIBS) $(HASH_LIBS)

# UnBaja Utility
$(UNBAJA): $(UNBAJA_OBJS) | $(OBJODIR) $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(UNBAJA_OBJS) $(XPDEV_LIBS) $(UTIL_LIBS)

# Node Utility
$(NODE): $(NODE_OBJS) $(ENCODE_LIB) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(NODE_OBJS) $(XPDEV_LIBS) $(ENCODE_LIBS)

# FIXSMB Utility
$(FIXSMB): $(FIXSMB_OBJS) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(FIXSMB_OBJS) $(SMBLIB_LIBS) $(XPDEV_LIBS) $(ENCODE_LIBS) $(HASH_LIBS)

# CHKSMB Utility
$(CHKSMB): $(CHKSMB_OBJS) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(CHKSMB_OBJS) $(SMBLIB_LIBS) $(XPDEV_LIBS) $(ENCODE_LIBS) $(HASH_LIBS)

# SMB Utility
$(SMBUTIL): $(SMBUTIL_OBJS) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(SMBUTIL_OBJS) $(SMBLIB_LIBS) $(XPDEV_LIBS) $(ENCODE_LIBS) $(HASH_LIBS)

# SBBSecho (FidoNet Packet Tosser)
$(SBBSECHO): $(SBBSECHO_OBJS) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(SBBSECHO_OBJS) $(SMBLIB_LIBS) $(XPDEV_LIBS) $(ENCODE_LIBS) $(HASH_LIBS) $(FILE_LIBS)

# SBBSecho Configuration Program
$(ECHOCFG): $(ECHOCFG_OBJS) $(ENCODE_LIB) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(UTIL_LDFLAGS) $(MT_LDFLAGS) -o $@ $(ECHOCFG_OBJS) $(UIFC-MT_LDFLAGS) $(SMBLIB_LIBS) $(UIFC-MT_LIBS) $(CIOLIB-MT_LIBS) $(XPDEV-MT_LIBS) $(ENCODE_LIBS)

# ADDFILES
$(ADDFILES): $(ADDFILES_OBJS) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(ADDFILES_OBJS) $(XPDEV_LIBS) $(SMBLIB_LIBS) $(ENCODE_LIBS) $(HASH_LIBS) $(FILE_LIBS)

# FILELIST
$(FILELIST): $(FILELIST_OBJS) $(ENCODE_LIB) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(FILELIST_OBJS) $(XPDEV_LIBS) $(SMBLIB_LIBS) $(ENCODE_LIBS) $(HASH_LIBS) $(FILE_LIBS)

# MAKEUSER
$(MAKEUSER): $(MAKEUSER_OBJS) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(MAKEUSER_OBJS) $(XPDEV_LIBS) $(SMBLIB_LIBS) $(ENCODE_LIBS) $(HASH_LIBS)

# JSDOOR
# The documentation registry needs the full server, and BUILD_JSDOCS
# changes the layout of jsSyncPropertySpec. Compile jsdoor's JS objects
# without it, separately from the copies linked into libsbbs.
ifdef BUILD_JSDOCS
JSDOOR_OBJS := $(filter-out $(JS_OBJS),$(JSDOOR_OBJS)) \
	$(patsubst $(MTOBJODIR)/%,$(MTOBJODIR)/door-%,$(filter $(JS_OBJS),$(JSDOOR_OBJS)))
$(MTOBJODIR)/door-%$(OFILE): %.cpp $(BUILD_DEPENDS) | $(MTOBJODIR) $(JS_DEPS) text.h
	@echo $(COMPILE_MSG) $<
	$(QUIET)$(CXX) -std=c++11 $(CFLAGS) $(CXXFLAGS) $(MT_CFLAGS) -UBUILD_JSDOCS -o $@ -c $<
$(MTOBJODIR)/door-%$(OFILE): %.c $(BUILD_DEPENDS) | $(MTOBJODIR) $(JS_DEPS) text.h
	@echo $(COMPILE_MSG) $<
	$(QUIET)$(CC) -std=c17 $(CFLAGS) $(CCFLAGS) $(MT_CFLAGS) -UBUILD_JSDOCS -o $@ -c $<
endif

# SpiderMonkey, linked statically here, holds pointers in 47 bits, and a PIE
# loads above that on Linux kernels with 48+ bit virtual addresses.
ifeq ($(machine),linux.aarch64)
 JSDOOR_LDFLAGS += -no-pie
endif
$(JSDOOR): $(XPTLS_SELECTION) $(XPTLS_LIB) $(JSDOOR_OBJS) $(ENCODE_LIB) $(HASH_LIB) | $(EXEODIR)
	@echo Linking $@
	echo CIOLIB: $(CIOLIB-MT_LDFLAGS)
	echo XPDEV: $(XPDEV-MT_LDFLAGS)
	$(QUIET)$(CXX) $(JS_CFLAGS) $(LDFLAGS) $(MT_LDFLAGS) $(JSDOOR_LDFLAGS) $(CIOLIB-MT_LDFLAGS) $(XPDEV-MT_LDFLAGS) -o $@ $(JSDOOR_OBJS) $(JS_LIBS) $(XPTLS_LIB) $(XPTLS_LIBS) $(UIFC-MT_LIBS) $(CIOLIB-MT_LIBS) $(SMBLIB_LIBS) $(ENCODE_LIBS) $(XPDEV-MT_LIBS) $(HASH_LIBS) $(FILE_LIBS)
ifeq ($(os), netbsd)
	paxctl +m $(JSDOOR)
endif

# JSEXEC
$(JSEXEC): $(JSEXEC_OBJS) | $(EXEODIR) $(SBBS)
	@echo Linking $@
	$(QUIET)$(CXX) $(LDFLAGS) $(MT_LDFLAGS) $(LIB_RPATH) -o $@ $(JSEXEC_OBJS) -lsbbs $(JS_LIBS) $(SMBLIB_LIBS) $(UIFC-MT_LIBS) $(CIOLIB-MT_LIBS) $(XPDEV-MT_LIBS)
	$(if $(CODESIGN),$(QUIET)$(CODESIGN))
ifeq ($(os), netbsd)
	paxctl +m $(JSEXEC)
endif

# JSDOCDUMP (BUILD_JSDOCS only)
ifdef BUILD_JSDOCS
$(JSDOCDUMP): $(MTOBJODIR)/jsdocdump$(OFILE) $(ENCODE_LIB) $(XPDEV-MT_LIB) $(JS_ARCHIVE) | $(EXEODIR) $(SBBS) $(WEBSRVR) $(MAILSRVR) $(SERVICES)
	@echo Linking $@
	$(QUIET)$(CXX) $(LDFLAGS) $(MT_LDFLAGS) $(LIB_RPATH) -o $@ $(MTOBJODIR)/jsdocdump$(OFILE) -lsbbs -lwebsrvr -lmailsrvr -lservices $(ENCODE_LIBS) $(JS_LIBS) $(XPDEV-MT_LIBS)

$(JSDOCREG_TEST): $(MTOBJODIR)/jsdocreg_test$(OFILE) $(ENCODE_LIB) $(XPDEV-MT_LIB) $(JS_ARCHIVE) | $(EXEODIR) $(SBBS)
	@echo Linking $@
	$(QUIET)$(CXX) $(LDFLAGS) $(MT_LDFLAGS) $(LIB_RPATH) -o $@ $(MTOBJODIR)/jsdocreg_test$(OFILE) -lsbbs $(ENCODE_LIBS) $(JS_LIBS) $(XPDEV-MT_LIBS)

all: $(JSDOCDUMP)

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

# ANS2ASC
$(ANS2ASC): $(OBJODIR)/ans2asc.o $(OBJODIR)/sauce.o $(BUILD_INFO_OBJ) $(XPDEV_LIB) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $^ -lm $(XPDEV_LIBS)

# ASC2ANS
$(ASC2ANS): $(OBJODIR)/asc2ans.o $(BUILD_INFO_OBJ) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $^

# SEXYZ
$(SEXYZ): $(SEXYZ_OBJS) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) $(MT_LDFLAGS) -o $@ $(SEXYZ_OBJS) $(HASH_LIBS) $(XPDEV-MT_LIBS)

# QWKNODES
$(QWKNODES): $(QWKNODES_OBJS) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(QWKNODES_OBJS) $(SMBLIB_LIBS) $(XPDEV_LIBS) $(ENCODE_LIBS) $(HASH_LIBS)

# SLOG
$(SLOG): $(SLOG_OBJS) | $(EXEODIR) $(SBBS)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) $(LIB_RPATH) -o $@ $(SLOG_OBJS) $(XPDEV_LIBS) -lsbbs

# DELFILES
$(DELFILES): $(DELFILES_OBJS) $(ENCODE_LIB) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(DELFILES_OBJS) $(SMBLIB_LIBS) $(XPDEV_LIBS) $(ENCODE_LIBS) $(HASH_LIBS) $(FILE_LIBS)

# DUPEFIND
$(DUPEFIND): $(DUPEFIND_OBJS) $(ENCODE_LIB) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(DUPEFIND_OBJS) $(SMBLIB_LIBS) $(HASH_LIBS) $(XPDEV_LIBS) $(ENCODE_LIBS)

# READSAUCE
$(READSAUCE): $(READSAUCE_OBJS) | $(EXEODIR) $(OBJODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(READSAUCE_OBJS) $(XPDEV_LIBS)

# PKTDUMP
$(PKTDUMP): $(PKTDUMP_OBJS) | $(OBJODIR) $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(PKTDUMP_OBJS) $(XPDEV_LIBS)

# FMSGDUMP
$(FMSGDUMP): $(FMSGDUMP_OBJS) | $(EXEODIR) $(OBJODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(FMSGDUMP_OBJS)

# TRASHMAN
$(TRASHMAN): $(TRASHMAN_OBJS) | $(EXEODIR) $(OBJODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $^ $(XPDEV_LIBS)

$(UPGRADE_TO_V319): $(UPGRADE_TO_V319_OBJS) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(UPGRADE_TO_V319_OBJS) $(SMBLIB_LIBS) $(XPDEV_LIBS) $(ENCODE_LIBS) $(HASH_LIBS) $(FILE_LIBS)

$(UPGRADE_TO_V320): $(UPGRADE_TO_V320_OBJS) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) $(CONSOLE_LDFLAGS) -o $@ $(UPGRADE_TO_V320_OBJS) $(SMBLIB_LIBS) $(XPDEV_LIBS) $(ENCODE_LIBS) $(HASH_LIBS)

ifdef SBBS_OFFICIAL
ifdef SBBSCTRL
$(EXEODIR)/textgen: $(TEXTGEN_OBJS) $(XPDEV_LIB) $(ENCODE_LIB) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(CC) -o $@ $(TEXTGEN_OBJS) $(XPDEV_LIB) $(ENCODE_LIB) -lm

# One textgen invocation produces all three source files. Stage them so
# editing a default string doesn't recompile every user of text.h.
TEXT_SOURCES := text.h text_id.c text_defaults.c
TEXT_STAMP := $(SRCODIR)/textgen.stamp
ifneq ($(filter-out $(wildcard $(TEXT_SOURCES)),$(TEXT_SOURCES)),)
$(TEXT_STAMP): FORCE
endif
$(TEXT_STAMP): $(SBBSCTRL)/text.dat $(EXEODIR)/textgen | $(SRCODIR)
	$(QUIET)cd $(SRCODIR) && ../$(EXEODIR)/textgen "$(abspath $(SBBSCTRL))" "$(abspath $(SBBSEXEC))"
	$(QUIET)for f in $(TEXT_SOURCES); do \
		cmp -s $(SRCODIR)/$$f $$f || mv $(SRCODIR)/$$f $$f || exit 1; \
	done
	$(QUIET)touch $@

$(TEXT_SOURCES): $(TEXT_STAMP)
	@test -f $@
endif
endif
