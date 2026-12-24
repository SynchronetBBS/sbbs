SRC_ROOT        = ..
include ${SRC_ROOT}/build/Common.gmake

CFLAGS  +=       -I${SRC_ROOT}/comio -I${SRC_ROOT}/sbbs3 $(XPDEV-MT_CFLAGS)
LDFLAGS +=       $(XPDEV-MT_LDFLAGS)
ifdef win
	OBJS += $(MTOBJODIR)$(DIRSEP)comio_win32$(OFILE)
	CFLAGS += -DTELNET_NO_DLL
else
	OBJS += $(MTOBJODIR)$(DIRSEP)comio_nix$(OFILE)
endif

vpath %.c ../comio ../sbbs3

# Optional MQTT support (publishes line state, caller and log to a broker)
ifndef WITHOUT_MOSQUITTO
 ifndef win
  ifeq ($(shell pkg-config 'libmosquitto >= 1.6.9' --exists && echo "yes"),yes)
   CFLAGS  += -DUSE_MOSQUITTO $(shell pkg-config libmosquitto --cflags)
   MQTT_LIBS = $(shell pkg-config libmosquitto --libs)
  endif
 endif
endif

SEXPOTS_LD = $(CC)
ifeq ($(WITH_DMODEM),1)
 SEXPOTS_LD = $(CXX)
 # The bundled API has additional entry points absent from installed headers.
 CFLAGS := -I$(DMODEM_DIR)/src/dmodem/frontend/embed $(CFLAGS) -DUSE_DMODEM
 # pkg-config --static includes dependencies but -lre can still select
 # an installed shared library from an earlier search directory.
 DMODEM_LIBS = $(DMODEM_LIB) $(DMODEM_SIP_LIB) $(DMODEM_RE_LIB)
 DMODEM_RE_DEPS = $(filter-out -lre,$(shell PKG_CONFIG_PATH="$(PKG_CONFIG_PATH)" pkg-config --static --libs $(DMODEM_PC)))
 ifdef win
  # MinGW's win32 thread model has no libpthread. Let the C++ driver
  # supply the static runtime in place of libre.pc's explicit -lstdc++.
  LDFLAGS += -static-libgcc -static-libstdc++
  DMODEM_LIBS += $(filter-out -pthread -lstdc++,$(DMODEM_RE_DEPS))
 else
  DMODEM_LIBS += $(DMODEM_RE_DEPS)
 endif
 ifdef USE_VENDORED_BOTAN
 dmodem: $(BOTAN_BUILD)
 endif
 .PHONY: dmodem
 dmodem:
	$(MAKE) -C $(3RDP_BUILD) dmodem
 $(DMODEM_LIB): dmodem
 $(MTOBJODIR)/sexpots$(OFILE): $(DMODEM_LIB)
 $(SEXPOTS): $(DMODEM_LIB)

 # Build the upstream test caller outside the installed program directory.
 SIP_CALLER = $(MTOBJODIR)/embed_cat
 $(SIP_CALLER): $(DMODEM_LIB) | $(MTOBJODIR)
	$(QUIET)$(CC) $(CFLAGS) -c $(DMODEM_DIR)/src/dmodem/frontend/embed/test/embed_cat.c -o $@.o
	$(QUIET)$(CXX) $(LDFLAGS) $(MT_LDFLAGS) -o $@ $@.o $(DMODEM_LIBS)
 .PHONY: test-sip test-callout
 test-sip: $(SEXPOTS) $(SIP_CALLER)
	python3 test_sip.py $(SEXPOTS) $(SIP_CALLER)
 test-callout: $(SEXPOTS) $(SIP_CALLER)
	python3 -B test_callout.py $(SEXPOTS) $(SIP_CALLER)
endif

$(MTOBJODIR)/sexpots$(OFILE): git_branch.h git_hash.h
$(SEXPOTS): $(XPDEV_DEPS) $(OBJS) | $(EXEODIR)
	@echo Linking $@
	$(QUIET)$(SEXPOTS_LD) $(LDFLAGS) $(MT_LDFLAGS) -o $@ $(OBJS) $(XPDEV-MT_LIBS) $(MQTT_LIBS) $(DMODEM_LIBS)

ifneq ($(GIT), NO)
git_hash.h: FORCE ../../.git
	$(QUIET)git log -1 HEAD --format="#define GIT_HASH \"%h\"" > $@.tmp
	$(QUIET)git log -1 HEAD --format="#define GIT_DATE \"%cd\"" '--date=format-local:%b %d %Y %H:%M' >> $@.tmp
	$(QUIET)git log -1 HEAD --format="#define GIT_TIME %cd" --date=unix >> $@.tmp
	$(QUIET)test -e $@ && diff $@.tmp $@ || cp $@.tmp $@
	$(QUIET)rm -f $@.tmp

git_branch.h: FORCE ../../.git
	$(QUIET)echo '#define GIT_BRANCH "'`git rev-parse --abbrev-ref HEAD`\" > $@.tmp
	$(QUIET)test -e $@ && diff $@.tmp $@ || cp $@.tmp $@
	$(QUIET)rm -f $@.tmp
endif

# Unix pseudo-terminal tests require a linker with --wrap (GNU ld or LLD).
ifndef win
 SERIAL_TEST = $(MTOBJODIR)/test_callout_serial
 SERIAL_WRAPS = comGetModemStatus comRaiseDTR comLowerDTR comWriteBuf comDrainOutput
 $(SERIAL_TEST): $(SEXPOTS) $(MTOBJODIR)/test_callout_serial$(OFILE)
	$(QUIET)$(SEXPOTS_LD) $(LDFLAGS) $(MT_LDFLAGS) -o $@ $(OBJS) $@$(OFILE) \
	    $(foreach fn,$(SERIAL_WRAPS),-Wl,--wrap=$(fn)) $(XPDEV-MT_LIBS) $(MQTT_LIBS) $(DMODEM_LIBS)
 .PHONY: test-callout-serial
 test-callout-serial: $(SERIAL_TEST)
	python3 -B test_callout_serial.py $(SERIAL_TEST)
endif
