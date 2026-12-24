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

# These objects embed the revision, including jsdoor which includes ver.cpp.
GIT_OBJS := ans2asc asc2ans chksmb fixsmb msg_id rechocfg sbbsecho scfgsave smbutil trashman
GIT_MT_OBJS := echocfg ftpsrvr jsdoor jsexec logfile mailsrvr msg_id rechocfg scfgsave \
	services sexyz ver websrvr writemsg xtrn_sec
$(addprefix $(OBJODIR)/,$(addsuffix $(OFILE),$(GIT_OBJS))): $(GIT_INFO)
$(addprefix $(MTOBJODIR)/,$(addsuffix $(OFILE),$(GIT_MT_OBJS))): $(GIT_INFO)
