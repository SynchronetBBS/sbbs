# program.mk

# Included by the makefile of a program that has its own directory here, to
# have ../GNUmakefile build it with CMake

PROGRAM := $(notdir $(CURDIR))

.PHONY: all $(PROGRAM)
all: $(PROGRAM)
$(PROGRAM):
	$(MAKE) -C .. $@

ifdef SBBSEXEC
.PHONY: install symlinks
install symlinks: all
	$(call EXEC_INSTALL,$@) $(EXEODIR)/*
endif
