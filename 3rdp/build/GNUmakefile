# $Id: GNUmakefile,v 1.63 2020/05/02 08:24:08 deuce Exp $

SRC_ROOT = ../../src
# Tell Common.gmake (via build/botan.gmake) not to install a
# subproject-side `botan:` delegation target — we define the real
# build rule ourselves below.  Without this, Common.gmake's stub
# rule collides with ours and gmake warns "overriding recipe".
IN_3RDP_BUILD := 1
# Cross platform/compiler definitions
include $(SRC_ROOT)/build/Common.gmake	# defines clean and output directory rules

JS_CONFIGURE_ARGS += $(EXTRA_JS_CONFIGURE_ARGS) --with-system-nspr --disable-tests --disable-shared-js --enable-threadsafe --prefix=$(shell echo `pwd`/$(JS_IDIR)) --enable-ctypes
ifdef DEBUG
 JS_CONFIGURE_ARGS += --enable-debug-symbols --disable-optimize
else
 JS_CONFIGURE_ARGS += --enable-optimize=-O3
endif
CXXFLAGS = -std=gnu++98
JS_CFLAGS = -std=gnu17
JS_CONFIGURE_ENV += 'MAKE=$(MAKE)'
ifeq ($(shell perl -e 'print "$(machine)"=~/\.arm/?"YES":"NO"'),YES)
 ifeq ($(shell perl -e 'print "$(machine)"=~/\.armv[1-6]/?"YES":"NO"'),YES)
  JS_CONFIGURE_ARGS += --with-cpu-arch=armv5te
 endif
 ifeq ($(shell perl -e 'print `gcc -v 2>&1`=~/--with-fpu=vfp/?"YES":"NO"'),YES)
  ifeq ($(shell perl -e 'print `gcc -v 2>&1`=~/--with-float=hard/?"YES":"NO"'),YES)
   JS_CFLAGS += -mfpu=vfp -mfloat-abi=hard
   CXXFLAGS += -mfpu=vfp -mfloat-abi=hard
   JS_CONFIGURE_ENV += 'ASFLAGS=-mfpu=vfp -mfloat-abi=hard'
  else
   JS_CFLAGS += -msoft-float
   CXXFLAGS += -msoft-float
   JS_CONFIGURE_ENV += 'ASFLAGS=-msoft-float'
  endif
 endif
endif
JS_CONFIGURE_ENV += "CFLAGS=$(JS_CFLAGS)"
# OS/2 and "GNU" (HURD?) also need this, but we never plan to support them.
ifneq ($(os),linux)
 ifneq ($(os),sunos)
  JS_CONFIGURE_ARGS += '--disable-tracejit'
 endif
endif
JS_CONFIGURE_ARGS += --build=$(shell cc -v 2>&1 | awk '/^Target:/ {print $$2}')
JS_CONFIGURE_ARGS += --host=$(shell cc -v 2>&1 | awk '/^Target:/ {print $$2}')
JS_CONFIGURE_ARGS += --target=$(shell $(CC) -v 2>&1 | awk '/^Target:/ {print $$2}')
ifeq ($(os),win32)
 JS_CONFIGURE_ARGS += '--with-windows-version=502' '--without-system-nspr' '--without-x' '--with-nspr-cflags=-I$(shell realpath $(3RDP_ROOT))/win32.release/nspr/include/nspr' '--with-nspr-libs=-L$(shell realpath $(3RDP_ROOT))/win32.release/nspr/lib -lplds4 -lplc4 -lnspr4'
endif
JS_CONFIGURE_ENV += CC="${CC}" CXX="${CXX}" CPP="${CPP}" CXXCPP="${CXXCPP}" LD="${LD}" AS="${AS}" MIDL="${MIDL}"
ifeq ($(os),darwin)
 JS_CONFIGURE_ARGS += '--enable-macos-target=${MIN_MAC_OSX_VERSION}'
endif
# Blacklist some machines...

JS_CONFIGURE_ENV += 'CXXFLAGS=$(CXXFLAGS)'

.PHONY: libmozjs botan
libmozjs: $(JSLIB_BUILD)
# Botan is only built when the caller asks for vendored (Common.gmake's
# probe sets USE_VENDORED_BOTAN when neither system Botan 3.13+ nor
# OpenSSL 3.0+ is available, plus any explicit USE_VENDORED_BOTAN=1
# override).  Otherwise `make botan` is a no-op so CI jobs can
# unconditionally invoke it and produce an empty archive.
ifdef USE_VENDORED_BOTAN
botan: $(BOTAN_BUILD)
else
botan: ; @:
endif

###############
# Directories #
###############
$(3RDPODIR):
	$(QUIET)$(IFNOTEXIST) mkdir $(3RDPODIR)

$(3RDPSRCDIR):
	$(QUIET)$(IFNOTEXIST) mkdir $(3RDPSRCDIR)

$(JS_SRC): | $(3RDPSRCDIR)
	$(QUIET)$(IFNOTEXIST) mkdir $(JS_SRC)

$(JS_IDIR): | $(3RDPODIR)
	$(QUIET)$(IFNOTEXIST) mkdir $(JS_IDIR)

$(JSLIB_BUILD): $(3RDP_ROOT)/dist/libmozjs.tgz $(3RDP_ROOT)/dist/libffi.tgz $(3RDP_ROOT)/build/js_src_jsnativestack_cpp.patch $(3RDP_ROOT)/build/js-configure.patch $(3RDP_ROOT)/build/js-configure.in.patch $(3RDP_ROOT)/build/imacro-asm-fix.patch $(3RDP_ROOT)/build/js-volatile-outside-functions.patch $(3RDP_ROOT)/build/js-Wno-misleading-indentation.patch $(3RDP_ROOT)/build/js-allow-python3.patch $(3RDP_ROOT)/build/js-no-rwx-pages.patch $(3RDP_ROOT)/build/js-disable-shell.patch $(3RDP_ROOT)/build/js-darwin-configure.patch $(3RDP_ROOT)/build/js-keep-ffi-cache.patch $(3RDP_ROOT)/build/js-support-mingw-cross.patch $(3RDP_ROOT)/build/js-int-main-conf.patch $(3RDP_ROOT)/build/js-include-headers.patch $(3RDP_ROOT)/build/js-macos-configure.patch $(3RDP_ROOT)/build/js-isfinite.patch $(3RDP_ROOT)/build/js-libffi-prefix.patch $(3RDP_ROOT)/build/js-map-aligned.patch $(3RDP_ROOT)/build/js-aarch64-47bit.patch $(3RDP_ROOT)/build/js-execute-script-in-scope.patch | $(JS_SRC) $(JS_IDIR)
	@echo Creating $@ ...
	$(QUIET)-rm -rf $(JS_SRC)/*
	$(QUIET)tar -xzpC $(JS_SRC) -f $(3RDPDISTDIR)/libmozjs.tgz
	$(QUIET)rm -rf $(JS_SRC)/js-1.8.5/js/src/ctypes/libffi/*
	$(QUIET)tar -xzC $(JS_SRC)/js-1.8.5/js/src/ctypes/libffi -f $(3RDPDISTDIR)/libffi.tgz
	$(QUIET)-mv $(JS_SRC)/js-1.8.5/js/src/ctypes/libffi/libffi*/* $(JS_SRC)/js-1.8.5/js/src/ctypes/libffi
	$(QUIET)echo "pthread_np.h" >> $(JS_SRC)/js-1.8.5/js/src/config/system-headers
	$(QUIET)patch -b -p0 -d $(JS_SRC)/js-1.8.5 < js_src_jsnativestack_cpp.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-configure.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-configure.in.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < imacro-asm-fix.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-volatile-outside-functions.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-Wno-misleading-indentation.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-allow-python3.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-config.guess.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-makefile.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-disable-warnings.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-disable-shell.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-no-rwx-pages.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-darwin-configure.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-keep-ffi-cache.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-support-mingw-cross.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-int-main-conf.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-include-headers.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-macos-configure.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-isfinite.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-libffi-prefix.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-map-aligned.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-aarch64-47bit.patch
	$(QUIET)patch -b -p0 -d $(JS_SRC) < js-execute-script-in-scope.patch
	-$(QUIET)cd $(JS_SRC)/js-1.8.5/js/src && autoconf-2.13
	-$(QUIET)cd $(JS_SRC)/js-1.8.5/js/src && autoconf2.13
	$(QUIET)chmod 0755 $(JS_SRC)/js-1.8.5/js/src/build/hcc
	$(QUIET)chmod 0755 $(JS_SRC)/js-1.8.5/js/src/build/hcpp
	$(QUIET)cd $(JS_SRC)/js-1.8.5/js/src && env $(JS_CONFIGURE_ENV) ./configure $(JS_CONFIGURE_ARGS)
ifdef VERBOSE
	$(QUIET)$(MAKE) -C $(JS_SRC)/js-1.8.5/js/src
else
	$(QUIET)$(MAKE) -s -C $(JS_SRC)/js-1.8.5/js/src
endif
	$(QUIET)$(MAKE) -C $(JS_SRC)/js-1.8.5/js/src install
	$(QUIET)$(MAKE) -C $(JS_SRC)/js-1.8.5/js/src/ctypes/libffi install

##########
# Botan  #
##########
#
# Built only when the consumer (usually SyncTERM) asks for it, because
# the system already has Botan 3.13+ / OpenSSL 3.0+ in the common case.
# No source patches.  The shared CMake build forces <algorithm> into
# MSVC builds to work around Botan 3.13's missing include in ocsp.cpp.
# Installs a static libbotan-3.a plus botan-3.pc under
# $(BOTAN_IDIR); consumers prepend $(BOTAN_PKGCONFIG_DIR) to
# PKG_CONFIG_PATH and every pkg-config lookup picks up the vendored
# copy transparently.
#
# Botan's configure.py auto-detects the target for native builds.
# For mingw cross-compile we explicitly pin --os=mingw and pass the
# cross toolchain; otherwise auto-detect would try to match the host.

ifeq ($(os),win64)
 # Quote --cc-bin: CXX can contain "ccache <path>" which would otherwise
 # split into two shell tokens and make configure.py treat the path as
 # an unknown positional ("Unhandled option(s): /path/to/g++").
 BOTAN_CONFIGURE_EXTRA := --os=mingw --cpu=x86_64 \
                          '--cc-bin=$(CXX)' '--ar-command=$(AR)'
else ifeq ($(os),win32)
 BOTAN_CONFIGURE_EXTRA := --os=mingw --cpu=x86 \
                          '--cc-bin=$(CXX)' '--ar-command=$(AR)'
else
 BOTAN_CONFIGURE_EXTRA :=
endif

# Only build the Botan modules SyncTERM (+ DeuceSSH) actually touches.
# Botan pulls transitive deps automatically under --minimized-build;
# this list names the top-level algorithms / protocols we CALL.  Keep
# synchronised with the matching block in src/build/SynchronetCrypto.cmake.
#
# tls12,tls13               — xp_tls (TelnetS, HTTPS)
# aes,cbc,cfb,ctr           — xp_cipher encrypted-INI + DeuceSSH AES-256/CTR
# chacha,chacha20poly1305   — xp_cipher ChaCha20 + TLS 1.3 AEAD
# rc4,des,cast128           — xp_cipher legacy decrypt-only paths
# hmac,pbkdf2,scrypt,pbes2  — xp_kdf + SSH MAC + encrypted CA keys
# sha1,sha2_32,sha2_64      — legacy fingerprints + current SHA-256/-512
# rsa,emsa_pssr,ed25519,    — SSH host/user keys + TLS sig/kex
# x25519,dh
# ecdsa,ecdh                — TLS 1.2/1.3 cert + kex
# ml_kem                    — SSH mlkem768x25519-sha256 post-quantum kex
# pcurves_secp{256,384,521} — NIST curves for TLS ECDSA
# x509                      — TLS cert chain parsing
# certstor_system           — TLS Web-PKI system trust facade
# certstor_flatfile         — Unix system CA bundle backend
# ffi                       — DeuceSSH backend cross-check tests
# system_rng,auto_rng       — RNG stack
# Line continuations in a := assignment fold to a single space
# between segments — the space confuses Botan's configure.py
# ("Unhandled option(s): ..."), so strip it back out after the join.
BOTAN_CERTSTOR_MODULES := certstor_system
ifeq ($(os),darwin)
 BOTAN_CERTSTOR_MODULES := $(BOTAN_CERTSTOR_MODULES),certstor_system_macos
else ifneq ($(filter win32 win64,$(os)),)
 BOTAN_CERTSTOR_MODULES := $(BOTAN_CERTSTOR_MODULES),certstor_system_windows
else
 BOTAN_CERTSTOR_MODULES := $(BOTAN_CERTSTOR_MODULES),certstor_flatfile
endif

BOTAN_MODULES := $(subst $() ,,tls12,tls13,aes,cbc,cfb,ctr,chacha,chacha20poly1305,\
rc4,des,cast128,hmac,pbkdf2,scrypt,pbes2,sha1,sha2_32,sha2_64,rsa,ed25519,\
x25519,dh,ecdsa,ecdh,emsa_pssr,ml_kem,pcurves_secp256r1,pcurves_secp384r1,\
pcurves_secp521r1,x509,$(BOTAN_CERTSTOR_MODULES),ffi,system_rng,auto_rng)

# Botan's generated Makefile doesn't use a jobserver, so -j has to be
# passed explicitly.  Detect a sane default; user can override with
# BOTAN_JOBS=N on the command line.
BOTAN_JOBS ?= $(shell nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)

# macOS universal-binary path.  Botan's configure.py probes a single
# CPU per source tree (build.h + the per-arch intrinsic .cpp module
# list are CPU-specific), so we extract twice into per-arch source
# directories, configure each with --cpu=<arch>, build, then lipo
# the two libbotan-3.a archives into a single fat one over the
# installed copy.  Headers + pkgconfig are arch-independent so the
# x86_64 install carries those.  Gated on os==darwin && FAT.
#
# MACOS_PORTABLE additionally pins per-arch microarch floors
# (Skylake / apple-m1) into --cc-abi-flags so the resulting fat
# archive matches what redistributable nightly builds want.
ifeq ($(os),darwin)
 ifdef FAT
  BOTAN_FAT := 1
 endif
endif

ifdef MACOS_PORTABLE
 BOTAN_FAT_X86_TUNE := -march=skylake
 BOTAN_FAT_ARM_TUNE := -mcpu=apple-m1
endif
ifdef MIN_MAC_OSX_VERSION
 BOTAN_VMIN_FLAG := -mmacosx-version-min=$(MIN_MAC_OSX_VERSION)
endif
BOTAN_FAT_X86_FLAGS := -arch x86_64 $(BOTAN_FAT_X86_TUNE) $(BOTAN_VMIN_FLAG)
BOTAN_FAT_ARM_FLAGS := -arch arm64  $(BOTAN_FAT_ARM_TUNE) $(BOTAN_VMIN_FLAG)

# The two per-arch source trees, only used when BOTAN_FAT is set.
BOTAN_FAT_X86_DIR := $(BOTAN_SRC)-x86_64
BOTAN_FAT_ARM_DIR := $(BOTAN_SRC)-arm64

# Common configure flags shared between single-arch and per-slice
# builds.  Spelled once so the FAT path mirrors the standard one.
BOTAN_CFG_BASE = python3 configure.py \
    --prefix=$(shell cd $(dir $(BOTAN_IDIR)) && pwd)/$(notdir $(BOTAN_IDIR)) \
    --disable-shared-library \
    --without-documentation \
    --build-targets=static \
    --minimized-build \
    --enable-modules=$(BOTAN_MODULES) \
    --build-tool=make

$(BOTAN_SRC): | $(3RDPSRCDIR)
	$(QUIET)$(IFNOTEXIST) mkdir $(BOTAN_SRC)

$(BOTAN_IDIR): | $(3RDPODIR)
	$(QUIET)$(IFNOTEXIST) mkdir $(BOTAN_IDIR)

ifdef BOTAN_FAT
$(BOTAN_BUILD): $(3RDP_ROOT)/dist/Botan.tar.xz GNUmakefile | $(BOTAN_SRC) $(BOTAN_IDIR)
	@echo Creating $@ ...  '(universal: x86_64 + arm64)'
	$(QUIET)# rm both per-arch trees so the post-extract rename
	$(QUIET)# `mv Botan-* <dir>` becomes a directory rename rather
	$(QUIET)# than an in-place move INTO an existing <dir>.
	$(QUIET)-rm -rf $(BOTAN_FAT_X86_DIR) $(BOTAN_FAT_ARM_DIR)
	$(QUIET)xz -dc $(3RDPDISTDIR)/Botan.tar.xz | tar -xf - -C $(dir $(BOTAN_FAT_X86_DIR))
	$(QUIET)mv $(dir $(BOTAN_FAT_X86_DIR))Botan-* $(BOTAN_FAT_X86_DIR)
	$(QUIET)xz -dc $(3RDPDISTDIR)/Botan.tar.xz | tar -xf - -C $(dir $(BOTAN_FAT_ARM_DIR))
	$(QUIET)mv $(dir $(BOTAN_FAT_ARM_DIR))Botan-* $(BOTAN_FAT_ARM_DIR)
	$(QUIET)# x86_64 slice: configure, build, install (the install
	$(QUIET)# carries headers + pkgconfig + an x86_64-only libbotan-3.a;
	$(QUIET)# we'll overwrite the .a with the lipo-merged one below).
	$(QUIET)cd $(BOTAN_FAT_X86_DIR) && $(BOTAN_CFG_BASE) \
	    --cpu=x86_64 --os=darwin \
	    --cc-abi-flags='$(BOTAN_FAT_X86_FLAGS)'
	$(QUIET)$(MAKE) -j$(BOTAN_JOBS) -C $(BOTAN_FAT_X86_DIR)
	$(QUIET)$(MAKE) -C $(BOTAN_FAT_X86_DIR) install
	$(QUIET)# arm64 slice: configure + build only (no install — its
	$(QUIET)# libbotan-3.a is the second input to lipo, the headers
	$(QUIET)# and pkgconfig are identical to the x86_64 install).
	$(QUIET)cd $(BOTAN_FAT_ARM_DIR) && $(BOTAN_CFG_BASE) \
	    --cpu=arm64 --os=darwin \
	    --cc-abi-flags='$(BOTAN_FAT_ARM_FLAGS)'
	$(QUIET)$(MAKE) -j$(BOTAN_JOBS) -C $(BOTAN_FAT_ARM_DIR)
	$(QUIET)# Lipo-merge the two single-arch archives over the installed one.
	$(QUIET)lipo -create \
	    $(BOTAN_FAT_X86_DIR)/libbotan-3.a \
	    $(BOTAN_FAT_ARM_DIR)/libbotan-3.a \
	    -output $(BOTAN_IDIR)/lib/libbotan-3.a
	$(QUIET)# Make botan-3.pc relocatable — same rationale as the
	$(QUIET)# single-arch path (see comment in else branch).
	$(QUIET)sed -e 's|^prefix=.*|prefix=$${pcfiledir}/../..|' \
	            -e 's|^libdir=.*|libdir=$${prefix}/lib|' \
	            $(BOTAN_PKGCONFIG_DIR)/botan-3.pc \
	            > $(BOTAN_PKGCONFIG_DIR)/botan-3.pc.new
	$(QUIET)mv $(BOTAN_PKGCONFIG_DIR)/botan-3.pc.new $(BOTAN_PKGCONFIG_DIR)/botan-3.pc
else
$(BOTAN_BUILD): $(3RDP_ROOT)/dist/Botan.tar.xz GNUmakefile | $(BOTAN_SRC) $(BOTAN_IDIR)
	@echo Creating $@ ...
	$(QUIET)-rm -rf $(BOTAN_SRC)
	$(QUIET)xz -dc $(3RDPDISTDIR)/Botan.tar.xz | tar -xf - -C $(dir $(BOTAN_SRC))
	$(QUIET)mv $(dir $(BOTAN_SRC))Botan-* $(BOTAN_SRC)
	$(QUIET)cd $(BOTAN_SRC) && $(BOTAN_CFG_BASE) $(BOTAN_CONFIGURE_EXTRA)
	$(QUIET)$(MAKE) -j$(BOTAN_JOBS) -C $(BOTAN_SRC)
	$(QUIET)$(MAKE) -C $(BOTAN_SRC) install
	$(QUIET)# Make botan-3.pc relocatable: Botan's install bakes in the
	$(QUIET)# absolute --prefix, which breaks CI pipelines where the
	$(QUIET)# archive is built in one runner concurrent-id's builds dir
	$(QUIET)# and extracted in another.  Rewrite prefix/libdir to use
	$(QUIET)# ${pcfiledir} so the .pc resolves relative to its own path.
	$(QUIET)# Portable (BSD+GNU) in-place edit via temp file.
	$(QUIET)sed -e 's|^prefix=.*|prefix=$${pcfiledir}/../..|' \
	            -e 's|^libdir=.*|libdir=$${prefix}/lib|' \
	            $(BOTAN_PKGCONFIG_DIR)/botan-3.pc \
	            > $(BOTAN_PKGCONFIG_DIR)/botan-3.pc.new
	$(QUIET)mv $(BOTAN_PKGCONFIG_DIR)/botan-3.pc.new $(BOTAN_PKGCONFIG_DIR)/botan-3.pc
endif
