# targets.mk

# Make 'include file' defining targets for Synchronet project

# LIBODIR, EXEODIR, LIBFILE, EXEFILE, and DELETE must be pre-defined

SBBS		= $(LIBODIR)/$(SHLIBPREFIX)sbbs$(SOFILE)
JSEXEC		= $(EXEODIR)/jsexec$(EXEFILE)

ifdef BUILD_JSDOCS
 JSDOCDUMP	= $(EXEODIR)/jsdocdump$(EXEFILE)
endif

GIT_INFO	= git_hash.h git_branch.h

# The default goal
all:

gtkutils: gtkmonitor gtkchat gtkuseredit gtkuserlist

# Build shared archives once in the parent. Skip only the recursive
# delegation targets in the children (-o), leaving the real archives
# as file prerequisites so changes still cause a relink.
GTK_DEPS := xpdev-mt smblib

.PHONY: gtkmonitor gtkuseredit gtkuserlist gtkchat
gtkmonitor gtkuseredit gtkuserlist: | $(SBBS) $(GTK_DEPS)
	$(MAKE) -C $@ $(addprefix -o ,$(GTK_DEPS))

gtkchat: | text.h $(JS_DEPS) $(GTK_DEPS) encode hash
	$(MAKE) -C $@ $(addprefix -o ,$(GTK_DEPS) encode hash)

ifdef SBBSEXEC
.PHONY: install
install: all
	$(call EXEC_INSTALL,install) $(EXEODIR)/* $(LIBODIR)/* */$(EXEODIR)/*

.PHONY: symlinks
symlinks: all
	$(call EXEC_INSTALL,symlinks) $(EXEODIR)/* $(LIBODIR)/* */$(EXEODIR)/*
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
  SETCAP_FILES += `sh $(SRC_ROOT)/build/exec_install.sh path $(SBBSEXEC) sbbs`
 endif
endif
.PHONY: setcap
setcap: all $(filter install symlinks,$(MAKECMDGOALS))
	sudo `whereis -b setcap | cut -d" " -f2` \
		$(foreach f,$(SETCAP_FILES),'cap_net_bind_service=+ep' $(f))
endif
