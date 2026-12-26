include ../use_cmake.mk
ifdef USE_CMAKE
include ../program.mk
else

UEDIT	=	$(EXEODIR)$(DIRSEP)uedit$(EXEFILE)

all: smblib uifc-mt ciolib-mt xpdev-mt $(UEDIT)

ifdef SBBSEXEC
.PHONY: install
install: all
	$(call EXEC_INSTALL,install) $(EXEODIR)/*

.PHONY: symlinks
symlinks: all
	$(call EXEC_INSTALL,symlinks) $(EXEODIR)/*
endif
$(UEDIT):	$(SMBLIB) $(UIFCLIB-MT) $(CIOLIB-MT) $(XPDEV-MT_LIB)

endif # !USE_CMAKE
