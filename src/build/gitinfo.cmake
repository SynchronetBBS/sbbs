# gitinfo.cmake -- shared Synchronet CMake helper: generate a git_hash.h
# (GIT_HASH / GIT_DATE / GIT_TIME) for any project, mirroring the src/sbbs3
# targets.mk recipe. Run at build time from a custom target, e.g.:
#   cmake -DOUT=<path/git_hash.h> -DSRCDIR=<source dir> -P <...>/build/gitinfo.cmake
# Writes the header only when its content changes (so it doesn't force a needless
# recompile), and falls back to "unknown" + the build time when git or the
# repository isn't available (e.g. building from a source tarball).
#
# A build from a DIRTY tree is marked, because otherwise the stamp describes a
# commit the binary isn't:
#
#   clean:  GIT_HASH "a1009085"    GIT_DATE = that COMMIT's date
#   dirty:  GIT_HASH "~a1009085"   GIT_DATE = the BUILD time
#
# With -DBRANCH_OUT=<path/git_branch.h>, also writes GIT_BRANCH there.
#
# The leading '~' is Vanilla Conquer's convention (see syncconquer/vanilla:
# "%s%s", GitUncommittedChanges ? "~" : "", GitShortSHA1) -- it reads as "based on
# this commit, plus uncommitted changes", and it cannot be mistaken for part of the
# hash. The DATE moves with it on purpose: the commit's timestamp says nothing
# about a binary carrying newer, uncommitted code, and reporting it invites exactly
# the mistake of thinking a freshly-built door is an old one. When there is no
# commit that describes the binary, the only honest date is when it was compiled.
#
# Dirtiness is judged from TRACKED changes under the trees that FEED the binary --
# src/ and 3rdp/. 3rdp holds no loose sources, but it does track the build patches
# (3rdp/build), the source tarballs they are applied to (3rdp/dist: libmozjs.tgz,
# Botan.tar.xz) and the prebuilt libs (win32/win64/darwin.release) -- all of which
# end up in the binary, so a local change there must mark the build too.
#
# Untracked files are ignored: a working install has hundreds, and every tree would
# read dirty forever. So is tracked churn OUTSIDE those trees -- LORD2 rewrites its
# own xtrn/lord2/*.dat as people play it, leaving them permanently modified on a
# live BBS, and those bytes are in no binary. Likewise exec/*.js, text/, ctrl/.
#
# A dirty stamp is rewritten only when the dirty state itself changes: the first
# line records a hash of HEAD plus the tracked diff, and while that still matches,
# the header (and its build time) is kept. Otherwise every build in a dirty tree
# would rewrite it with a new time and recompile everything that includes it.
# The time a dirty build reports is therefore when its current changes were
# first built, not the last no-op build.

# A source archive has no repository, but does have the headers made (for
# src/sbbs3) from the commit it was created from. Not used in a repository, where
# they may be left over from an older build.
set(_root "${CMAKE_CURRENT_LIST_DIR}/../..")
set(_shipped "${_root}/src/sbbs3")
if(NOT EXISTS "${_root}/.git" AND EXISTS "${_shipped}/git_hash.h"
        AND EXISTS "${_shipped}/git_branch.h")
    configure_file("${_shipped}/git_hash.h" "${OUT}" COPYONLY)
    if(BRANCH_OUT)
        configure_file("${_shipped}/git_branch.h" "${BRANCH_OUT}" COPYONLY)
    endif()
    return()
endif()

set(GIT_HASH "unknown")
set(GIT_DATE "")
set(GIT_TIME "0")
set(_dirty "")

find_package(Git QUIET)

# Before the dirty tree check, which can return early
if(BRANCH_OUT)
    set(_branch "")
    if(GIT_FOUND)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -C "${SRCDIR}" rev-parse --abbrev-ref HEAD
            OUTPUT_VARIABLE _branch OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    endif()
    if(NOT _branch)
        set(_branch "unknown")
    endif()
    set(_content "#define GIT_BRANCH \"${_branch}\"\n")
    set(_old "")
    if(EXISTS "${BRANCH_OUT}")
        file(READ "${BRANCH_OUT}" _old)
    endif()
    if(NOT _old STREQUAL _content)
        file(WRITE "${BRANCH_OUT}" "${_content}")
    endif()
endif()

if(GIT_FOUND)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${SRCDIR}" log -1 HEAD --format=%h
        OUTPUT_VARIABLE _h OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE _r ERROR_QUIET)
    if(_r EQUAL 0 AND _h)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -C "${SRCDIR}" status --porcelain -uno -- :/src :/3rdp
            OUTPUT_VARIABLE _st OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE _sr ERROR_QUIET)
        if(_sr EQUAL 0 AND NOT _st STREQUAL "")
            set(_dirty "~")
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" -C "${SRCDIR}" rev-parse HEAD
                OUTPUT_VARIABLE _head ERROR_QUIET)
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" -C "${SRCDIR}" diff HEAD --no-ext-diff --no-color --binary -- :/src :/3rdp
                OUTPUT_VARIABLE _diff ERROR_QUIET)
            string(SHA1 _tree "${_head}${_diff}")
            set(_stamp "/* dirty tree ${_tree} */")
            if(EXISTS "${OUT}")
                file(STRINGS "${OUT}" _first LIMIT_COUNT 1)
                if(_first STREQUAL _stamp)
                    return()    # same dirty state: keep the header and its time
                endif()
            endif()
        endif()
        set(GIT_HASH "${_dirty}${_h}")
        if(_dirty STREQUAL "")
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" -C "${SRCDIR}" log -1 HEAD --format=%cd "--date=format-local:%b %d %Y %H:%M"
                OUTPUT_VARIABLE GIT_DATE OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" -C "${SRCDIR}" log -1 HEAD --format=%cd --date=unix
                OUTPUT_VARIABLE GIT_TIME OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        endif()
    endif()
endif()

# No commit describes this binary (dirty tree, or no git at all) -> stamp the build.
if(GIT_DATE STREQUAL "")
    string(TIMESTAMP GIT_DATE "%b %d %Y %H:%M")
endif()
if(GIT_TIME STREQUAL "" OR GIT_TIME STREQUAL "0")
    string(TIMESTAMP GIT_TIME "%s")
endif()

set(_content "")
if(DEFINED _stamp)
    set(_content "${_stamp}\n")
endif()
string(APPEND _content "#define GIT_HASH \"${GIT_HASH}\"\n#define GIT_DATE \"${GIT_DATE}\"\n#define GIT_TIME ${GIT_TIME}\n")
set(_old "")
if(EXISTS "${OUT}")
    file(READ "${OUT}" _old)
endif()
if(NOT _old STREQUAL _content)
    file(WRITE "${OUT}" "${_content}")
endif()
