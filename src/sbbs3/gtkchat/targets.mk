GTKCHAT	=	$(EXEODIR)/gtkchat$(EXEFILE)

all: xpdev-mt smblib $(MTOBJODIR) $(EXEODIR) $(GTKCHAT)

ifdef SBBSEXEC
.PHONY: install
install: all
	$(call EXEC_INSTALL,install) $(EXEODIR)/*

.PHONY: symlinks
symlinks: all
	$(call EXEC_INSTALL,symlinks) $(EXEODIR)/*
endif

$(GTKCHAT):	$(XPDEV-MT_LIB) $(SMBLIB) | $(EXEODIR)
