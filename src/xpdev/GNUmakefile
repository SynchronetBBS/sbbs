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


$(XPDEV_LIB_BUILD): $(DEPS) $(OBJS) check-command | $(LIBODIR)
	$(call archive,$(OBJS))

$(XPDEV_SHLIB_BUILD): $(DEPS) $(OBJS) check-command | $(LIBODIR)
	$(call link,$(MKSHLIB) $(LDFLAGS) $(OBJS) $(SHLIBOPTS) -o $@)

$(XPDEV-MT_LIB_BUILD): $(DEPS) $(MTOBJS) check-command | $(LIBODIR)
	$(call archive,$(MTOBJS))

$(XPDEV-MT_SHLIB_BUILD): $(DEPS) $(MTOBJS) check-command | $(LIBODIR)
	$(call link,$(MKSHLIB) $(LDFLAGS) $(MTOBJS) $(SHLIBOPTS) -o $@)

# CMake builds the test programs
TEST_PROGRAMS := wraptest mixertest sopenfile lockfile showlocks xptime xpprintf_test
# All in one run: two at once (with -j) would write the same files
.PHONY: test tests $(TEST_PROGRAMS) cmake-tests
test tests $(TEST_PROGRAMS): cmake-tests
cmake-tests:
	$(QUIET)$(MAKE) --no-print-directory -C tests $(filter test $(TEST_PROGRAMS),$(MAKECMDGOALS))
