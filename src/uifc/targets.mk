UIFCTEST	=	$(EXEODIR)$(DIRSEP)uifctest$(EXEFILE)
UIFCLIB-MT_BUILD	=	$(LIBODIR)$(DIRSEP)$(LIBPREFIX)uifc_mt$(LIBFILE)

all: $(UIFCLIB-MT_BUILD)

test: xpdev-mt ciolib-mt mtlib $(EXEODIR) $(UIFCTEST)

mtlib: $(UIFCLIB-MT_BUILD)

# Library dependencies.
$(UIFCTEST):	$(CIOLIB-MT) $(XPDEV-MT_LIB) $(UIFCLIB-MT_BUILD)
