SRC_ROOT	?=	..
include $(SRC_ROOT)/build/Common.gmake

ifdef XP_SEM
 MTOBJS	+=	$(MTOBJODIR)$(DIRSEP)xpsem$(OFILE)
endif
ifndef win
 MTOBJS	+=	$(MTOBJODIR)$(DIRSEP)xpevent$(OFILE)
endif

CFLAGS +=  -I. $(XPDEV_CFLAGS)
MT_CFLAGS	+=	$(XPDEV-MT_CFLAGS)

ifdef WITH_SDL_AUDIO
 MTOBJS	+=	$(MTOBJODIR)$(DIRSEP)sdlfuncs$(OFILE)
 OBJS	+=	$(OBJODIR)$(DIRSEP)sdlfuncs$(OFILE)
endif


# Executable Build Rule
$(WRAPTEST): $(MTOBJODIR)/wraptest.o $(DEPS) check-command | $(EXEODIR)
	$(call link,$(CC) -o $@ $(LDFLAGS) $(MT_LDFLAGS) $(command_inputs) $(XPDEV-MT_LIB_BUILD) -lm $(XPDEV-MT_LIBS))

$(MIXERTEST): $(MTOBJODIR)/mixertest.o $(DEPS) check-command | $(EXEODIR)
	$(call link,$(CC) -o $@ $(LDFLAGS) $(MT_LDFLAGS) $(command_inputs) $(XPDEV-MT_LIB_BUILD) -lm $(XPDEV-MT_LIBS))

$(SOPENFILE): $(MTOBJODIR)/sopenfile.o $(DEPS) check-command | $(EXEODIR)
	$(call link,$(CC) -o $@ $(LDFLAGS) $(MT_LDFLAGS) $(command_inputs) $(XPDEV-MT_LIB_BUILD) -lm $(XPDEV-MT_LIBS))

$(LOCKFILE): $(OBJODIR)/lockfile.o $(DEPS) check-command | $(EXEODIR)
	$(call link,$(CC) -o $@ $(LDFLAGS) $(command_inputs) $(XPDEV_LIB_BUILD) -lm $(XPDEV-LIBS))

$(SHOWLOCKS): $(OBJODIR)/showlocks.o $(DEPS) check-command | $(EXEODIR)
	$(call link,$(CC) -o $@ $(LDFLAGS) $(command_inputs) $(XPDEV_LIB_BUILD) -lm $(XPDEV-LIBS))

$(XPTIME): $(OBJODIR)/xptime.o $(XPDEV_LIB_BUILD) check-command
	$(call link,$(CC) -o $@ $(LDFLAGS) $(command_inputs) $(XPDEV_LIB_BUILD) -lm)

$(XPDEV_LIB_BUILD): $(DEPS) $(OBJS) check-command | $(LIBODIR)
	$(call archive,$(OBJS))

$(XPDEV_SHLIB_BUILD): $(DEPS) $(OBJS) check-command | $(LIBODIR)
	$(call link,$(MKSHLIB) $(LDFLAGS) $(OBJS) $(SHLIBOPTS) -o $@)

$(XPDEV-MT_LIB_BUILD): $(DEPS) $(MTOBJS) check-command | $(LIBODIR)
	$(call archive,$(MTOBJS))

$(XPDEV-MT_SHLIB_BUILD): $(DEPS) $(MTOBJS) check-command | $(LIBODIR)
	$(call link,$(MKSHLIB) $(LDFLAGS) $(MTOBJS) $(SHLIBOPTS) -o $@)

xpprintf_test: xpprintf.c $(DEPS)
	@echo Linking $@
	$(QUIET)$(CC) $(CFLAGS) $(MT_CFLAGS) -DXP_PRINTF_TEST $< -o $@ $(LDFLAGS) $(MT_LDFLAGS) $(XPDEV-MT_LIB_BUILD) -lm $(XPDEV-MT_LIBS)
