GTKUSERLIST	=	$(EXEODIR)$(DIRSEP)gtkuserlist$(EXEFILE)

all: xpdev-mt $(MTOBJODIR) $(EXEODIR) $(GTKUSERLIST)

ifdef SBBSEXEC
.PHONY: install
install: all
	$(call EXEC_INSTALL,install) $(EXEODIR)/*

.PHONY: symlinks
symlinks: all
	$(call EXEC_INSTALL,symlinks) $(EXEODIR)/*
endif

$(GTKUSERLIST):	$(XPDEV-MT_LIB) $(SMBLIB) | $(EXEODIR)
