@rem gitinfo.bat -- generate git_hash.h / git_branch.h for the MSVC build.
@rem
@rem A build from a DIRTY tree is marked, because otherwise the stamp describes a
@rem commit the binary isn't:
@rem
@rem   clean:  GIT_HASH "a1009085"    GIT_DATE = that COMMIT's date
@rem   dirty:  GIT_HASH "~a1009085"   GIT_DATE = the BUILD time
@rem
@rem The leading '~' is Vanilla Conquer's convention ("based on this commit, plus
@rem uncommitted changes"). The DATE moves with it on purpose: the commit's
@rem timestamp says nothing about a binary carrying newer, uncommitted code, and
@rem reporting it invites the mistake of thinking a fresh build is an old one.
@rem
@rem Dirtiness is judged from TRACKED changes under the trees that FEED the binary
@rem -- src/ and 3rdp/. 3rdp holds no loose sources, but it tracks the build patches
@rem (3rdp/build), the tarballs they patch (3rdp/dist) and the prebuilt libs, all of
@rem which end up in the binary, so a local change there must mark the build too. Untracked files are ignored (a working
@rem install has hundreds), as is tracked churn elsewhere -- LORD2 rewrites its own
@rem xtrn/lord2/*.dat as people play it, and those bytes are in no binary.
@rem
@rem Each header is written to a temporary file and replaces the real one only
@rem when its content differs, so an unchanged header keeps its timestamp and
@rem MSBuild doesn't recompile everything that includes it. A dirty stamp is
@rem rewritten only when the dirty state itself changes: the first line records
@rem a hash of HEAD plus the tracked diff, and while that still matches, the
@rem header (and its build time) is kept. The time a dirty build reports is
@rem therefore when its current changes were first built, not the last no-op
@rem build.
@rem
@rem Mirrors ../build/gitinfo.cmake (the doors) and sbbs3's targets.mk. The
@rem dirty-build timestamp comes from PowerShell's Get-Date: a bare `date` here
@rem runs cmd.exe's built-in DATE command (which shadows Git's usr/bin\date.exe,
@rem even when spelled `date.exe`), and it would try to *set* the clock from the
@rem format string, fail, and write its interactive prompt into git_hash.h.
@setlocal
@set TMPHDR=git_hash.h.%RANDOM%.tmp
@set GIT_DIRTY=
@for /f "delims=" %%d in ('git status --porcelain -uno -- :/src :/3rdp') do @set GIT_DIRTY=1
@if not defined GIT_DIRTY goto clean
@for /f %%t in ('^(git rev-parse HEAD ^& git diff HEAD --no-ext-diff --no-color --binary -- :/src :/3rdp^) ^| git hash-object --stdin') do @set GIT_TREE=%%t
@if exist git_hash.h findstr /l /x /c:"/* dirty tree %GIT_TREE% */" git_hash.h >nul && goto branch
@>"%TMPHDR%" echo /* dirty tree %GIT_TREE% */
@git log -1 HEAD --format="#define GIT_HASH \"~%%h\"" >> "%TMPHDR%"
@for /f "usebackq delims=" %%d in (`powershell -NoProfile -Command "Get-Date -Format 'MMM dd yyyy HH:mm'"`) do @>>"%TMPHDR%" echo #define GIT_DATE "%%d"
@for /f "usebackq delims=" %%t in (`powershell -NoProfile -Command "[DateTimeOffset]::Now.ToUnixTimeSeconds()"`) do @>>"%TMPHDR%" echo #define GIT_TIME %%t
@call :replace git_hash.h
@goto branch
:clean
@git log -1 HEAD --format="#define GIT_HASH \"%%h\"" > "%TMPHDR%"
@git log -1 HEAD --format="#define GIT_DATE \"%%cd\"" "--date=format-local:%%b %%d %%Y %%H:%%M" >> "%TMPHDR%"
@git log -1 HEAD --format="#define GIT_TIME %%cd" --date=unix >> "%TMPHDR%"
@call :replace git_hash.h
:branch
@set TMPHDR=git_branch.h.%RANDOM%.tmp
@for /f "delims=" %%b in ('git rev-parse --abbrev-ref HEAD') do @>"%TMPHDR%" echo #define GIT_BRANCH "%%b"
@call :replace git_branch.h
@exit /b 0

@rem Replace %1 with %TMPHDR% only if they differ (or %1 doesn't exist yet).
:replace
@if not exist "%TMPHDR%" exit /b 0
@fc /b "%TMPHDR%" %1 >nul 2>&1 && (del "%TMPHDR%") || (move /y "%TMPHDR%" %1 >nul)
@exit /b 0
