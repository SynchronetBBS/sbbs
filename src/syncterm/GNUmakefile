# Builds with CMakeLists.txt

SRC_ROOT	:=	..
WINVER ?= 0xA00
WINNT ?= 0xA00
WIN32_IE ?= 0xA00
NTDDI ?= 0x0A000006
include ${SRC_ROOT}/build/Common.gmake

.DEFAULT_GOAL := all
.PHONY: all

DESTDIR	?=
PREFIX	?= /usr/local
MANPREFIX ?= $(PREFIX)/share

cmake_on = $(if $($(1)),-D$(or $(2),$(1))=ON)

CMAKE_PROGRAMS	:= syncterm
CMAKE_TESTS	:= termtest xfer_queue_test xmodem_cancel_test conn_buffer_test ssh_log_test
CMAKE_ARGS	= -DCMAKE_INSTALL_PREFIX=$(PREFIX) \
	$(if $(SYSTEM_LIST_DIR),-DSYSTEM_LIST_DIR=$(SYSTEM_LIST_DIR)) \
	-DMANPREFIX=$(MANPREFIX) \
	$(if $(DESKTOPDIR),-DDESKTOPDIR=$(DESKTOPDIR)) \
	-DCRYPTO_BACKEND=$(CRYPTO_BACKEND) -DXP_CRYPTO_BACKEND=$(XP_CRYPTO_BACKEND) \
	$(foreach option,OOII DEUCESSH CRYPTO JPEG_XL SNDFILE \
		GDI QUARTZ SDL WAYLAND X11 XRANDR XRENDER XINERAMA \
		ALSA COREAUDIO OSS PIPEWIRE PORTAUDIO PULSEAUDIO, \
		$(call cmake_on,WITHOUT_$(option))) \
	$(if $(USE_SDL_AUDIO),,-DWITHOUT_SDL_AUDIO=ON) \
	$(call cmake_on,NO_X,WITHOUT_X11) \
	$(call cmake_on,WITHOUT_ALSA_SOUND,WITHOUT_ALSA) \
	$(call cmake_on,NO_PULSEAUDIO,WITHOUT_PULSEAUDIO) \
	$(call cmake_on,NO_PIPEWIRE,WITHOUT_PIPEWIRE) \
	$(if $(WITH_RETRO),-DWITHOUT_RETRO=OFF) \
	$(if $(win),-DXPDEV_WINVER=$(WINVER))
CMAKE_DEPS	:= $(if $(USE_VENDORED_BOTAN),botan)
ifdef win
 CCFLAGS	+= -DNTDDI_VERSION=$(NTDDI)
endif
ifeq ($(os),darwin)
 CMAKE_ARGS	+= -DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$(CURDIR)/$(CMAKE_ODIR)/bin
endif
include ${SRC_ROOT}/build/cmake.gmake

ifeq ($(os),darwin)
 all: syncterm
 syncterm:
	$(QUIET)mkdir -p $(EXEODIR)
	$(QUIET)rm -rf $(EXEODIR)/SyncTERM.app
	$(QUIET)cp -R $(CMAKE_ODIR)/bin/syncterm.app $(EXEODIR)/SyncTERM.app
	$(QUIET)cp $(CMAKE_ODIR)/bin/syncterm.app/Contents/MacOS/syncterm $(EXEODIR)
endif

CMAKE_INSTALL	= $(CMAKE) --install $(CMAKE_ODIR) $(if $(DEBUG),,--strip)

.PHONY: install
install: syncterm
	DESTDIR=$(DESTDIR) $(CMAKE_INSTALL)
	gzip -9nf $(DESTDIR)$(MANPREFIX)/man/man1/syncterm.1
ifeq ($(os),darwin)
	rm -rf $(DESTDIR)$(PREFIX)/bin/syncterm.app
	install $(if $(DEBUG),,-s) $(EXEODIR)/syncterm $(DESTDIR)$(PREFIX)/bin
endif

.PHONY: dpkg
dpkg: syncterm
	@echo Creating $@
	${QUIET}rm -rf dpkg
	${QUIET}DESTDIR=dpkg$(DESTDIR) $(CMAKE_INSTALL)
	${QUIET}gzip -9nf dpkg$(DESTDIR)$(MANPREFIX)/man/man1/syncterm.1
	${QUIET}mkdir -p dpkg/DEBIAN dpkg${DESTDIR}${PREFIX}/share/doc/syncterm
	${QUIET}install -m 0644 LICENCE dpkg${DESTDIR}${PREFIX}/share/doc/syncterm/copyright
	${QUIET}gzip -9n < CHANGES > dpkg${DESTDIR}${PREFIX}/share/doc/syncterm/changelog.gz
	${QUIET}sed -E -e "s|%%ARCH%%|$(shell dpkg-architecture -q DEB_BUILD_ARCH)|g" < dpkg-control.in > dpkg/DEBIAN/control
	${QUIET}dpkg-deb --root-owner-group -b dpkg syncterm_1.10a-${shell date -u +%Y%m%d}_${shell dpkg-architecture -q DEB_BUILD_ARCH}.deb
	${QUIET}rm -rf dpkg

.PHONY: test
test: cmake-build
	$(QUIET)$(MAKE) --no-print-directory -C $(CMAKE_ODIR) all
	cd $(CMAKE_ODIR) && ctest --output-on-failure

# M1 RIP parser vectors.  Drives rip_test/parser_vectors/* through the
# running harness on $RIP_HARNESS_HOST:$RIP_HARNESS_PORT (default
# portable:1516).  Requires the harness and both terminals connected;
# does NOT start them itself.  See rip_test/parser_vectors/README.md.
.PHONY: parser_vectors
parser_vectors:
	@echo Running RIP parser_vectors against harness
	${QUIET}python3 rip_test/parser_vectors/run_vectors.py

devel: tags cscope.out

cscope.out: cscope.files
	cscope -b

tags: cscope.files
	exctags -VL cscope.files

cscope.files::
	find . ../conio ../xpdev -name '*.c' -o -name '*.cpp' -o -name '*.h' > cscope.files
	echo ../sbbs3/telnet.c >> cscope.files
	echo ../sbbs3/telnet.h >> cscope.files
	echo ../sbbs3/zmodem.c >> cscope.files
	echo ../sbbs3/zmodem.h >> cscope.files
	echo ../sbbs3/xmodem.h >> cscope.files
	echo ../hash/crc16.c >> cscope.files
	echo ../hash/crc16.h >> cscope.files
	echo ../hash/crc32.c >> cscope.files
	echo ../hash/crc32.h >> cscope.files

.PHONY: syncterm-clean
clean: syncterm-clean
syncterm-clean:
	rm -rf dpkg
