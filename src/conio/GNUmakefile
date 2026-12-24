SRC_ROOT = ..
# Cross platform/compiler definitions
include $(SRC_ROOT)/build/Common.gmake	# defines clean and output directory rules

CFLAGS += $(XPDEV-MT_CFLAGS) $(HASH_CFLAGS) $(ENCODE_CFLAGS) $(CIOLIB-MT_CFLAGS)
VPATH = $(SRCODIR)

ifdef win
 NEED_KEY_EVENTS := 1
 ifndef WITHOUT_GDI
  OBJS	+=	$(MTOBJODIR)$(DIRSEP)win32gdi$(OFILE)
  NEED_BITMAP := 1
 endif
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)SDL_win32_main$(OFILE)
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)win32cio$(OFILE)
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)ciolib_res$(OFILE)
else
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)curs_cio$(OFILE)
endif
ifndef NO_X
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)x_events$(OFILE)
 OBJS	+=      $(MTOBJODIR)$(DIRSEP)x_cio$(OFILE)
 NEED_BITMAP := 1
 NEED_KEY_EVENTS := 1
endif

ifdef WITH_WAYLAND
 NEED_BITMAP := 1
 NEED_KEY_EVENTS := 1
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)wl_dynload$(OFILE)
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)wl_cio$(OFILE)
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)wl_events$(OFILE)
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)wl_proto$(OFILE)
endif

ifdef WITH_QUARTZ
 NEED_BITMAP := 1
 NEED_KEY_EVENTS := 1
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)cg_cio$(OFILE)
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)cg_events$(OFILE)
endif

ifdef WITH_SDL
 NEED_BITMAP := 1
 NEED_KEY_EVENTS := 1
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)sdl_con$(OFILE)
 OBJS	+=      $(MTOBJODIR)$(DIRSEP)sdlfuncs$(OFILE)
endif

ifdef WITH_RETRO
 NEED_BITMAP := 1
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)retro$(OFILE)
endif

ifeq ($(os),netbsd)
 ifndef USE_SYSTEM_CURSES
  CFLAGS	+=	-DN_CURSES_LIB
 endif
endif

ifeq ($(shell if [ -e /usr/include/ncursesw/ncurses.h ] ; then echo YES ; fi),YES)
 CFLAGS += -DDEBIAN_HATES_YOU
endif

ifdef NEED_BITMAP
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)bitmap_con$(OFILE)
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)scale$(OFILE)
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)xbr$(OFILE)
endif

ifdef NEED_KEY_EVENTS
 OBJS	+=	$(MTOBJODIR)$(DIRSEP)key$(OFILE)
endif



# CIOLIB Library Link Rule
$(CIOLIB-MT_BUILD): $(OBJS) $(CIOLIB_INTERPOLATE_TARGET) | $(LIBODIR)
	@echo Creating $@ ...
ifdef FAT
	$(QUIET)$(DELETE) $@
endif
	$(QUIET)$(AR) rc $@ $(OBJS)
	$(QUIET)$(RANLIB) $@

$(CIOLIB-MT_SHLIB_BUILD): $(OBJS) | $(LIBODIR)
	@echo Creating $@
	$(QUIET)$(MKSHLIB) $(LDFLAGS) $(OBJS) $(SHLIBOPTS) -o $@

ifdef win
mtlib: $(MTOBJODIR)$(DIRSEP)ciolib_res${OFILE}

dl-mtlib: $(MTOBJODIR)$(DIRSEP)ciolib_res${OFILE}

$(MTOBJODIR)$(DIRSEP)ciolib_res${OFILE}: ciolib.rc syncicon64.ico ciolib.manifest | $(MTOBJODIR)
	@echo Creating $< ...
	$(QUIET)${WINDRES} $(WINDRESFLAGS) -O coff -i ciolib.rc -o $@
endif

quittest: quittest.c $(CIOLIB-MT_BUILD)
	${QUIET}$(CC) $(CFLAGS) $(MT_CFLAGS) $(LDFLAGS) $(MT_LDFLAGS) $(XPDEV-MT_LDFLAGS) quittest.c -o $@ $(CIOLIB-MT_LIBS) $(XPDEV-MT_LIBS)

scale_spinner: scale_spinner.c $(CIOLIB-MT_BUILD)
	${QUIET}$(CC) $(CFLAGS) $(MT_CFLAGS) $(LDFLAGS) $(MT_LDFLAGS) $(XPDEV-MT_LDFLAGS) scale_spinner.c -o $@ $(CIOLIB-MT_LIBS) $(XPDEV-MT_LIBS)

cterm_test: cterm_test.c $(CIOLIB-MT_BUILD) $(HASH_LIB) $(ENCODE_LIB)
	@echo Building $@ ...
	${QUIET}$(CC) $(CFLAGS) $(MT_CFLAGS) $(LDFLAGS) $(MT_LDFLAGS) $(XPDEV-MT_LDFLAGS) $(ENCODE_LDFLAGS) $(HASH_LDFLAGS) cterm_test.c -o $@ $(CIOLIB-MT_LIBS) $(ENCODE_LIBS) $(HASH_LIBS) $(XPDEV-MT_LIBS)
