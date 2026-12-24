GTKUSEREDIT	=	$(EXEODIR)$(DIRSEP)gtkuseredit$(EXEFILE)

all: xpdev-mt smblib $(MTOBJODIR) $(EXEODIR) $(GTKUSEREDIT)

ifdef SBBSEXEC
.PHONY: install
install: all
	$(call EXEC_INSTALL,install) $(EXEODIR)/*

.PHONY: symlinks
symlinks: all
	$(call EXEC_INSTALL,symlinks) $(EXEODIR)/*
endif

$(GTKUSEREDIT):	$(XPDEV-MT_LIB) $(SMBLIB) | $(EXEODIR)
