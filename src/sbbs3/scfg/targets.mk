# targets.mk

# Make 'include file' defining targets for Synchronet SCFG project

include ../use_cmake.mk
ifdef USE_CMAKE
include ../program.mk
else

SCFG	=	$(EXEODIR)/scfg$(EXEFILE)

all:		xpdev-mt \
		uifc-mt \
		ciolib-mt \
		smblib \
		encode \
		hash \
		$(SCFG)

ifdef SBBSEXEC
.PHONY: install
install: all
	$(call EXEC_INSTALL,install) $(EXEODIR)/*

.PHONY: symlinks
symlinks: all
	$(call EXEC_INSTALL,symlinks) $(EXEODIR)/*
endif

$(SCFG):	$(SMBLIB) $(XPDEV-MT_LIB) $(UIFCLIB-MT) $(CIOLIB-MT)

endif # !USE_CMAKE
