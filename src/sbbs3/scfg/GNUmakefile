SRC_ROOT	?= ../..
include ${SRC_ROOT}/build/Common.gmake
ifndef USE_CMAKE # Otherwise, see ../program.mk
include ../xptls.mk

# Builds no libraries, so its LIBODIR never exists
LDFLAGS	:=	$(filter-out -L$(LIBODIR),$(LDFLAGS))

CFLAGS	+=	-DSCFG -I.. -I../../comio $(SMBLIB_CFLAGS) $(UIFC-MT_CFLAGS) $(CIOLIB-MT_CFLAGS) $(XPDEV-MT_CFLAGS) $(ENCODE_CFLAGS) $(HASH_CFLAGS)
LDFLAGS	+=	$(SMBLIB_LDFLAGS) $(ENCODE_LDFLAGS) $(HASH_LDFLAGS) $(UIFC-MT_LDFLAGS) $(CIOLIB-MT_LDFLAGS) $(XPDEV-MT_LDFLAGS)

vpath %.c ..

# The parent passes the object it already built. A standalone SCFG
# build delegates to the same Git stamp rules.
ifndef BUILD_INFO_OBJ
BUILD_INFO_OBJ := ../$(OBJODIR)/build_info$(OFILE)
$(BUILD_INFO_OBJ): FORCE
	$(MAKE) -C .. NO_CMAKE=1 $(OBJODIR)/build_info$(OFILE)
endif
CFLAGS += -DSBBS_BUILD_INFO_OBJECT
OBJS += $(BUILD_INFO_OBJ)

$(SCFG): $(OBJS) $(XPTLS_LIB) $(HASH_LIB) $(ENCODE_LIB) check-command | $(EXEODIR) $(MTOBJODIR)
	$(call link,$(CXX) $(LDFLAGS) $(MT_LDFLAGS) -o$@ $(OBJS) $(SMBLIB_LIBS) $(ENCODE_LIBS) $(HASH_LIBS) $(UIFC-MT_LIBS) $(CIOLIB-MT_LIBS) $(XPTLS_LIB) $(XPTLS_LIBS) $(XPDEV-MT_LIBS))

# Regenerate the SCFG option search index (scfgindex.h) from the scfg*.c
# sources. Only wired up for SBBS_OFFICIAL builds so downstream users
# without Python pick up the checked-in header as-is.
ifdef SBBS_OFFICIAL
INDEX_SOURCES := $(filter-out scfgsrch.c,$(wildcard scfg*.c))

scfgindex.h: $(INDEX_SOURCES) gen_option_index.py
	@echo Regenerating $@
	$(QUIET)python3 gen_option_index.py

$(MTOBJODIR)/scfgsrch$(OFILE): scfgindex.h
endif

endif # !USE_CMAKE
