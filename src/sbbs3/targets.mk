# targets.mk

# Make 'include file' defining targets for Synchronet project

# LIBODIR, EXEODIR, LIBFILE, EXEFILE, and DELETE must be pre-defined

SBBS		= $(LIBODIR)/$(SHLIBPREFIX)sbbs$(SOFILE)
FTPSRVR		= $(LIBODIR)/$(SHLIBPREFIX)ftpsrvr$(SOFILE)
WEBSRVR		= $(LIBODIR)/$(SHLIBPREFIX)websrvr$(SOFILE)
MAILSRVR	= $(LIBODIR)/$(SHLIBPREFIX)mailsrvr$(SOFILE)
SERVICES	= $(LIBODIR)/$(SHLIBPREFIX)services$(SOFILE)
SBBSCON		= $(EXEODIR)/sbbs$(EXEFILE)
SBBSMONO	= $(EXEODIR)/sbbsmono$(EXEFILE)
JSEXEC		= $(EXEODIR)/jsexec$(EXEFILE)
JSDOOR		= $(EXEODIR)/jsdoor$(EXEFILE)
NODE		= $(EXEODIR)/node$(EXEFILE)
BAJA		= $(EXEODIR)/baja$(EXEFILE)
UNBAJA		= $(EXEODIR)/unbaja$(EXEFILE)
FIXSMB		= $(EXEODIR)/fixsmb$(EXEFILE)
CHKSMB		= $(EXEODIR)/chksmb$(EXEFILE)
SMBUTIL		= $(EXEODIR)/smbutil$(EXEFILE)
SBBSECHO	= $(EXEODIR)/sbbsecho$(EXEFILE)
ECHOCFG		= $(EXEODIR)/echocfg$(EXEFILE)
MAKEUSER	= $(EXEODIR)/makeuser$(EXEFILE)
ANS2ASC		= $(EXEODIR)/ans2asc$(EXEFILE)
ASC2ANS		= $(EXEODIR)/asc2ans$(EXEFILE)
SEXYZ		= $(EXEODIR)/sexyz$(EXEFILE)
QWKNODES	= $(EXEODIR)/qwknodes$(EXEFILE)
SLOG		= $(EXEODIR)/slog$(EXEFILE)
DUPEFIND	= $(EXEODIR)/dupefind$(EXEFILE)
READSAUCE	= $(EXEODIR)/readsauce$(EXEFILE)
PKTDUMP		= $(EXEODIR)/pktdump$(EXEFILE)
FMSGDUMP	= $(EXEODIR)/fmsgdump$(EXEFILE)
TRASHMAN	= $(EXEODIR)/trashman$(EXEFILE)
UPGRADE_TO_V319 = $(EXEODIR)/upgrade_to_v319$(EXEFILE)
UPGRADE_TO_V320 = $(EXEODIR)/upgrade_to_v320$(EXEFILE)

UTILS		= $(FIXSMB) $(CHKSMB) \
			  $(SMBUTIL) $(BAJA) $(NODE) \
			  $(SBBSECHO) $(ECHOCFG) \
			  $(ADDFILES) $(FILELIST) $(MAKEUSER) \
			  $(ANS2ASC) $(ASC2ANS)  $(UNBAJA) \
			  $(QWKNODES) $(SLOG) \
			  $(DELFILES) $(DUPEFIND) \
			  $(SEXYZ) $(READSAUCE) \
			  $(PKTDUMP) $(FMSGDUMP) \
			  $(TRASHMAN) \
			  $(UPGRADE_TO_V319) \
			  $(UPGRADE_TO_V320)

GIT_INFO	= git_hash.h git_branch.h

all:	$(GIT_INFO) dlls utils console scfg uedit umonitor

gitinfo:	$(GIT_INFO)

console:	$(JS_DEPS) xpdev-mt smblib \
		$(MTOBJODIR) $(LIBODIR) $(EXEODIR) \
		dlls \
		$(SBBSCON) $(JSEXEC)

utils:	smblib xpdev-mt xpdev ciolib-mt uifc-mt \
		$(LIBODIR) $(OBJODIR) $(MTOBJODIR) $(EXEODIR) \
		$(UTILS)

gtkutils: gtkmonitor gtkchat gtkuseredit gtkuserlist

.PHONY: standalone-utils
standalone-utils: $(FIXSMB) $(CHKSMB) \
			  $(SMBUTIL) $(BAJA) $(NODE) \
			  $(SBBSECHO) $(ECHOCFG) \
			  $(ADDFILES) $(FILELIST) $(MAKEUSER) \
			  $(ANS2ASC) $(ASC2ANS)  $(UNBAJA) \
			  $(QWKNODES) \
			  $(DELFILES) $(DUPEFIND) \
			  $(SEXYZ) $(READSAUCE) \
			  $(PKTDUMP) $(FMSGDUMP) $(TRASHMAN)

.PHONY: libdeps
libdeps: $(JS_DEPS) gitinfo smblib xpdev-mt $(MTOBJODIR) $(LIBODIR)

.PHONY: libsbbs
libsbbs: libdeps $(SBBS)

.PHONY: libftpsrvr
libftpsrvr: libdeps $(FTPSRVR)

.PHONY: libmailsrvr
libmailsrvr: libdeps $(MAILSRVR)

.PHONY: libservices
libservices: libdeps $(SERVICES)

.PHONY: libwebsrvr
libwebsrvr: libdeps $(WEBSRVR)

dlls:	libsbbs libftpsrvr libmailsrvr libservices libwebsrvr

mono:	xpdev-mt smblib \
		$(MTOBJODIR) $(EXEODIR) \
		$(SBBSMONO)

# These sub-makes compile sources of ours that include text.h, which the
# official-tree rule regenerates.  Order them after it so a parallel build
# cannot compile them while textgen is rewriting the header.
.PHONY: scfg
scfg: | text.h
	$(MAKE) -C scfg

.PHONY: uedit
uedit: uifc-mt | text.h
	$(MAKE) -C uedit

.PHONY: umonitor
umonitor: uifc-mt | text.h
	$(MAKE) -C umonitor

.PHONY: gtkmonitor
gtkmonitor: | text.h
	$(MAKE) -C gtkmonitor

.PHONY: gtkchat
gtkchat: | text.h
	$(MAKE) -C gtkchat

.PHONY: gtkuseredit
gtkuseredit: | text.h
	$(MAKE) -C gtkuseredit

.PHONY: gtkuserlist
gtkuserlist: | text.h
	$(MAKE) -C gtkuserlist

ifdef SBBSEXEC
.PHONY: install
install: all
	install $(EXEODIR)/* $(SBBSEXEC)
	install $(LIBODIR)/* $(SBBSEXEC)
	install */$(EXEODIR)/* $(SBBSEXEC)

.PHONY: symlinks
symlinks: all
	ln -sf `realpath $(EXEODIR)/*` $(SBBSEXEC)
	ln -sf `realpath $(LIBODIR)/*` $(SBBSEXEC)
	ln -sf `realpath */$(EXEODIR)/*` $(SBBSEXEC)
endif

.PHONY: FORCE
FORCE:

ifneq ($(GIT), NO)
# A build from a DIRTY tree is marked, because otherwise the stamp describes a
# commit the binary isn't:
#
#   clean:  GIT_HASH "a1009085"    GIT_DATE = that COMMIT's date
#   dirty:  GIT_HASH "~a1009085"   GIT_DATE = the BUILD time
#
# The leading '~' is Vanilla Conquer's convention ("based on this commit, plus
# uncommitted changes"). The DATE moves with it on purpose: the commit's timestamp
# says nothing about a binary carrying newer, uncommitted code, and reporting it
# invites the mistake of thinking a freshly-built program is an old one. With no
# commit that describes the binary, the only honest date is when it was compiled.
#
# Dirtiness is judged from TRACKED changes under the trees that FEED the binary --
# src/ and 3rdp/. 3rdp holds no loose sources, but it tracks the build patches
# (3rdp/build), the tarballs they patch (3rdp/dist) and the prebuilt libs, all of
# which end up in the binary, so a local change there must mark the build too.  Untracked files are ignored (a working install has hundreds, so
# every tree would read dirty), as is tracked churn elsewhere -- LORD2 rewrites its
# own xtrn/lord2/*.dat as people play it, and those bytes are in no binary.
#
# A dirty stamp is rewritten only when the dirty state itself changes: the first
# line records a hash of HEAD plus the tracked diff, and while that still matches,
# the header (and its build time) is kept. Otherwise every make in a dirty tree
# would rewrite it with a new time and recompile and relink everything that
# includes it. The time a dirty build reports is therefore when its current
# changes were first built, not the last no-op make.
# Mirrored in ../build/gitinfo.cmake (the doors) and ../build/gitinfo.bat (MSVC).
git_hash.h: FORCE ../../.git
	$(QUIET)if [ -n "`git status --porcelain -uno -- :/src :/3rdp`" ]; then \
		tree=`{ git rev-parse HEAD; git diff HEAD --no-ext-diff --no-color --binary -- :/src :/3rdp; } | git hash-object --stdin`; \
		if [ -e $@ ] && grep -qxF "/* dirty tree $$tree */" $@; then \
			cp $@ $@.tmp; \
		else \
			echo "/* dirty tree $$tree */" > $@.tmp; \
			echo "#define GIT_HASH \"~`git log -1 HEAD --format=%h`\"" >> $@.tmp; \
			date '+#define GIT_DATE "%b %d %Y %H:%M"' >> $@.tmp; \
			date '+#define GIT_TIME %s' >> $@.tmp; \
		fi; \
	else \
		git log -1 HEAD --format="#define GIT_HASH \"%h\"" > $@.tmp; \
		git log -1 HEAD --format="#define GIT_DATE \"%cd\"" '--date=format-local:%b %d %Y %H:%M' >> $@.tmp; \
		git log -1 HEAD --format="#define GIT_TIME %cd" --date=unix >> $@.tmp; \
	fi
	$(QUIET)test -e $@ && diff $@.tmp $@ || cp $@.tmp $@
	$(QUIET)rm -f $@.tmp

git_branch.h: FORCE ../../.git
	$(QUIET)echo '#define GIT_BRANCH "'`git rev-parse --abbrev-ref HEAD`\" > $@.tmp
	$(QUIET)test -e $@ && diff $@.tmp $@ || cp $@.tmp $@
	$(QUIET)rm -f $@.tmp
endif

ifeq ($(os),linux)
# Copying sbbs drops its file capabilities, so run after install/symlinks
# and set them on the installed copy too (#699)
SETCAP_FILES := $(EXEODIR)/sbbs
ifdef SBBSEXEC
 ifneq ($(filter install,$(MAKECMDGOALS)),)
  SETCAP_FILES += $(SBBSEXEC)/sbbs
 endif
endif
.PHONY: setcap
setcap: all $(filter install symlinks,$(MAKECMDGOALS))
	sudo `whereis -b setcap | cut -d" " -f2` \
		$(foreach f,$(SETCAP_FILES),'cap_net_bind_service=+ep' $(f))
endif

.PHONY: sexyz
sexyz:	$(SEXYZ)

.PHONY: jsdoor
jsdoor: $(GIT_INFO) $(JS_DEPS) $(CRYPT_DEPS) $(XPDEV-MT_LIB) $(SMBLIB) $(UIFCLIB-MT) $(CIOLIB-MT) $(JSDOOR)

# Library dependencies
$(SBBS):
$(FTPSRVR): $(SMBLIB) 
$(WEBSRVR): $(ENCODE_LIB)
$(MAILSRVR):
$(SERVICES): 
$(SBBSCON): $(XPDEV-MT_LIB) $(SMBLIB)
$(SBBSMONO): $(XPDEV-MT_LIB) $(SMBLIB)
$(JSEXEC): $(XPDEV-MT_LIB) $(SMBLIB)
$(JSDOOR): $(XPDEV-MT_LIB)
$(NODE): $(XPDEV_LIB)
$(BAJA): $(XPDEV_LIB) $(SMBLIB) $(HASH_LIB)
$(UNBAJA): $(XPDEV_LIB) $(HASH_LIB)
$(FIXSMB): $(XPDEV_LIB) $(SMBLIB) $(HASH_LIB) $(ENCODE_LIB)
$(CHKSMB): $(XPDEV_LIB) $(SMBLIB) $(HASH_LIB) $(ENCODE_LIB)
$(SMBUTIL): $(XPDEV_LIB) $(SMBLIB) $(HASH_LIB) $(ENCODE_LIB)
$(SBBSECHO): $(XPDEV_LIB) $(SMBLIB) $(HASH_LIB) $(ENCODE_LIB)
$(ECHOCFG): $(XPDEV-MT_LIB) $(SMBLIB) $(UIFCLIB-MT) $(CIOLIB-MT)
$(ADDFILES): $(XPDEV_LIB) $(SMBLIB) $(HASH_LIB) $(ENCODE_LIB)
$(FILELIST): $(XPDEV_LIB) $(SMBLIB) $(HASH_LIB)
$(MAKEUSER): $(XPDEV_LIB) $(HASH_LIB) $(ENCODE_LIB)
$(ANS2ASC):
$(ASC2ANS):
$(PKTDUMP): $(XPDEV_LIB)
$(SEXYZ): $(XPDEV-MT_LIB) $(SMBLIB) $(HASH_LIB)
$(QWKNODES): $(XPDEV_LIB) $(HASH_LIB) $(ENCODE_LIB)
$(SLOG): $(XPDEV_LIB)
$(DELFILES): $(XPDEV_LIB) $(SMBLIB) $(HASH_LIB)
$(DUPEFIND): $(XPDEV_LIB) $(SMBLIB) $(HASH_LIB)
$(READSAUCE): $(XPDEV_LIB)
$(TRASHMAN): $(XPDEV_LIB)
$(UPGRADE_TO_V319): $(XPDEV_LIB) $(SMBLIB) $(HASH_LIB) $(ENCODE_LIB)
$(UPGRADE_TO_V320): $(XPDEV_LIB) $(HASH_LIB) $(ENCODE_LIB)

