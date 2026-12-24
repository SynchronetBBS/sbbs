# Bootstrap generated headers before the first compile. After that, -MMD
# tracks the actual headers. Replacing an archive alone only needs a relink.
# Nearly all C++ sources use sbbs.h, directly or through another header.
JS_CPP := $(filter-out ansi_parser%.cpp mqtt%.cpp terminal_ssh.cpp tls_credentials_cache.cpp,$(wildcard *.cpp))
JS_OBJS := $(patsubst %.cpp,$(MTOBJODIR)/%$(OFILE),$(JS_CPP)) \
	$(addprefix $(MTOBJODIR)/,$(addsuffix $(OFILE),ident jsdebug mime sbbscon sockopts)) \
	$(addprefix $(OBJODIR)/,$(addsuffix $(OFILE),slog upgrade_to_v319 upgrade_to_v320))

$(JS_OBJS): | $(JS_DEPS) text.h
$(addprefix $(OBJODIR)/,$(addsuffix $(OFILE),date_str load_cfg readtext sbbsecho text_defaults userdat)): | text.h
$(addprefix $(MTOBJODIR)/,$(addsuffix $(OFILE),date_str userdat)): | text.h

# Only this object reads the generated headers. Keep its symbols local
# so each server reports its own revision even when loaded with libsbbs.
BUILD_INFO_OBJ := $(OBJODIR)/build_info$(OFILE)
$(BUILD_INFO_OBJ): $(GIT_INFO)
$(BUILD_INFO_OBJ): CCFLAGS += -fvisibility=hidden
