@echo off
rem ===========================================================================
rem build.bat - Build every Win32-buildable door under src\doors from one
rem             command.  The *nix counterpart is build.sh.
rem
rem   Usage:  build.bat                    (build every door, keep going on error)
rem           build.bat syncdoom syncduke  (build only the named doors)
rem           build.bat clean              (delete the build trees, then exit)
rem           build.bat clean all          (delete the build trees, then build)
rem           build.bat deploy             (install what is already built, then exit)
rem           build.bat deploy syncdoom    (install only the named doors)
rem           build.bat -l                 (list the targets and exit)
rem           build.bat -q                 (quiet: log to .build-logs\win32\, show failures)
rem
rem This is an umbrella over the per-door build systems -- it does NOT replace
rem them, and it passes no argument a door's own build.bat wouldn't accept.
rem
rem Two kinds of door build on Windows.  The modern C/C++ doors (syncdoom,
rem syncduke, ...) each ship a build.bat that drives MSVC -- CMake + Visual
rem Studio 2022, or the engine's own solution generator for SyncSCUMM -- and
rem vendor their own copy of libtermgfx.  The Clans instead ships an MSVC
rem solution, built here with MSBuild; it is the one legacy door with a Windows
rem project.  Nothing has a build order against anything else.
rem
rem The remaining legacy doors are plain make(1) trees that link ..\odoors and
rem assume a Unix toolchain, so --list reports them as unavailable instead of
rem failing one by one.  Use build.sh for those.
rem
rem Unlike build.sh there is no libODoors prerequisite step: the Win32 OpenDoors
rem import library (src\odoors\ODoorW.lib) is prebuilt and tracked in git, and
rem The Clans links it straight from there.
rem
rem Win32 (x86) is the only target, deliberately.  A Win32 door runs on a Win32
rem and a Win64 Synchronet host alike -- the DOOR32.SYS comm handle is 32-bit-
rem significant -- which is why each door's own build.bat defaults to, and in
rem three cases accepts nothing but, Win32.  "x64" is refused here rather than
rem passed down.  That is the target, not the compiler: the doors with enough
rem code to need it (SyncRPG, SyncSCUMM, The Clans) build their Win32 output
rem with the x64-hosted cl.exe, the 32-bit one having too little address space
rem to survive a parallel build.
rem Release-only for the same reason: no per-door build.bat takes
rem a "debug" argument.  (clans.sln does carry a Debug configuration, but one
rem target out of eight is not enough to make "debug" mean anything here.)
rem
rem Building does NOT touch any live install -- "deploy" does that, and never
rem builds anything.  Keeping the two separate means a sysop can rebuild and test
rem before pushing a new binary to a live BBS.  It runs each door's own deploy.js
rem with jsexec; The Clans has none and has to be installed by hand.
rem
rem Unlike a per-door build.bat, a failure here is not fatal: every remaining
rem target is still attempted and a pass/fail summary is printed at the end.
rem The exit status is non-zero if any target failed.
rem ===========================================================================
setlocal enabledelayedexpansion

rem --- Source dir = location of this script (no trailing backslash) ----------
rem The SB_ prefix on the state below is not decoration: every child build
rem inherits this environment, and cmd has no way to hide a variable from it.
rem RC, CONFIG and PLATFORM all mean something down there -- CMake reads %RC%
rem as the resource compiler, and MSBuild turns any environment variable into a
rem property of the same name -- so a bare "set RC=0" here is a build failure in
rem a door. It was: a leaked RC=0 made syncrpg's Ninja configure resolve rc.exe
rem to the file literally named "0" that sits in Synchronet's exec dir on PATH.
set "SRCDIR=%~dp0"
set "SRCDIR=%SRCDIR:~0,-1%"
rem Logs go in a win32 subdirectory of the one build.sh uses: this checkout is
rem shared with the *nix host, so both scripts can run -q against the same tree
rem and would otherwise overwrite each other's per-target logs.
set "LOGDIR=%SRCDIR%\.build-logs\win32"
set "SB_CONFIG=Release"
set "SB_PLATFORM=Win32"
set "DOCLEAN="
set "DOALL="
set "DODEPLOY="
set "DOLIST="
set "QUIET="
set "SELECTED="

call :targets

rem --- Parse arguments -------------------------------------------------------
rem "clean", "all" and "deploy" are argument words rather than flags, matching
rem what the per-door build.bat scripts accept.  Anything else is a target name.
:parseargs
if "%~1"=="" goto argsdone
set "ARG=%~1"
if /I "!ARG!"=="-h"       goto usage
if /I "!ARG!"=="--help"   goto usage
if /I "!ARG!"=="/?"       goto usage
if /I "!ARG!"=="-l"       ( set "DOLIST=1" & goto nextarg )
if /I "!ARG!"=="--list"   ( set "DOLIST=1" & goto nextarg )
if /I "!ARG!"=="-q"       ( set "QUIET=1"  & goto nextarg )
if /I "!ARG!"=="--quiet"  ( set "QUIET=1"  & goto nextarg )
if /I "!ARG!"=="clean"    ( set "DOCLEAN=1" & goto nextarg )
if /I "!ARG!"=="all"      ( set "DOALL=1"  & goto nextarg )
if /I "!ARG!"=="deploy"   ( set "DODEPLOY=1" & goto nextarg )
if /I "!ARG!"=="release"  goto nextarg
if /I "!ARG!"=="Win32"    goto nextarg
if /I "!ARG!"=="x64"      goto no_x64
if /I "!ARG!"=="debug"    goto no_debug
if "!ARG:~0,1!"=="-" (
    1>&2 echo build.bat: unknown option '!ARG!'
    1>&2 echo build.bat: try 'build.bat --help'
    exit /b 2
)
call :lookup "!ARG!"
if "!FOUND!"=="nowin32" (
    1>&2 echo build.bat: '!ARG!' has no Windows build -- it is a make^(1^) + libODoors
    1>&2 echo build.bat: tree with no MSVC project. Build it with .\build.sh instead.
    exit /b 2
)
if "!FOUND!"=="" (
    1>&2 echo build.bat: unknown target '!ARG!'
    1>&2 echo build.bat: try 'build.bat --list'
    exit /b 2
)
set "SELECTED=!SELECTED! !ARG!"
:nextarg
shift
goto parseargs
:argsdone

if defined DOLIST goto list
if defined DODEPLOY goto deploy

rem The targets to act on: every buildable one, or just the ones named.
set "SB_NAMED=%SELECTED%"
if not defined SELECTED set "SELECTED=%TARGETS%"

rem Each door's build.bat locates its own cmake (PATH, else the copy bundled
rem with VS 2022), so checking for cmake here would be misleading -- what they
rem all genuinely need is the VS 2022 toolchain.
set "VSED="
for %%E in (Professional Enterprise Community BuildTools) do (
    if not defined VSED (
        if exist "C:\Program Files\Microsoft Visual Studio\2022\%%E\Common7\Tools\VsDevCmd.bat" set "VSED=%%E"
    )
)
if not defined VSED echo [build] WARNING: Visual Studio 2022 not found -- every door will fail 1>&2

if defined QUIET if not exist "%LOGDIR%" mkdir "%LOGDIR%"

rem --- Clean -----------------------------------------------------------------
rem Done here rather than by forwarding "clean" to each door's build.bat: those
rem scripts all clean and then BUILD, so there is no way to ask them for a clean
rem alone.  Only build-msvc is removed; build\ is the *nix tree, which is
rem build.sh's business even when both exist side by side on a shared checkout.
rem
rem One thing this cannot do: syncscumm's own `build.bat clean` additionally
rem drops the backends\platform\synchronet junction and restores the tracked
rem symlink file underneath it.  Run that door's script directly when you want
rem the source tree back the way git checked it out.
if defined DOCLEAN (
    for %%T in (%SELECTED%) do call :clean_target %%T
    if not defined DOALL (
        echo [build] Clean complete.
        exit /b 0
    )
    echo.
)

rem --- Build -----------------------------------------------------------------
rem Each door's own build.bat already parallelizes internally, so targets are
rem built one at a time rather than oversubscribing the machine.
set /a NRES=0
set /a NPASS=0
set /a NFAIL=0

echo [build] Configuration: %SB_CONFIG% ^(%SB_PLATFORM%^)
echo.

for %%T in (%SELECTED%) do call :run_one %%T

rem --- Summary ---------------------------------------------------------------
echo ==========================================================
echo  Build summary ^(%SB_CONFIG% / %SB_PLATFORM%^)
echo ==========================================================
set "SB_BUILT="
for /L %%I in (1,1,%NRES%) do (
    for /f "tokens=1-3" %%a in ("!RES_%%I!") do (
        call :pad "%%b"
        echo  %%a   !PADDED! %%cs
        if "%%a"=="PASS" if exist "%SRCDIR%\!DIR_%%b!\deploy.js" set "SB_BUILT=!SB_BUILT! %%b"
    )
)
echo ----------------------------------------------------------
echo  %NPASS% passed, %NFAIL% failed
if defined QUIET echo  Logs: %LOGDIR%
if not defined SB_BUILT goto summary_done
rem After a failure, name the doors that did build: a bare "deploy" would also
rem install whatever an earlier build left behind for the failed ones.
if not defined SB_NAMED if %NFAIL% equ 0 set "SB_BUILT="
echo  Built, but not installed. To install: build.bat deploy!SB_BUILT!
:summary_done
echo.

if %NFAIL% gtr 0 exit /b 1
exit /b 0

rem ===========================================================================
rem Subroutines
rem ===========================================================================

rem --- Target table ----------------------------------------------------------
rem KIND_<name> is how the target is built, DIR_<name> where from (relative to
rem this script):
rem
rem   bat      the door ships build.bat -- Win32 Release, "clean" handled above
rem   msbuild  an MSVC solution named by SLN_<name>, built with MSBuild
rem
rem Order does not matter: every door vendors what it needs.
:targets
set "TARGETS=syncconquer syncdoom syncdrive syncduke syncmoo1 syncretro syncrpg syncscumm clans"
for %%T in (%TARGETS%) do (
    set "KIND_%%T=bat"
    set "DIR_%%T=%%T"
)

rem The Clans is the exception: no build.bat, but src\clans.sln builds the game
rem and its fifteen devkit tools.  Everything lands in clans-src\bin, named
rem <tool>.Win32.Release.exe -- there is no deploy.js for this one.
set "KIND_clans=msbuild"
set "DIR_clans=clans-src\src"
set "SLN_clans=clans.sln"

rem Doors with no Windows build at all: make(1) trees that link ..\odoors and
rem assume a Unix toolchain (uname-suffixed outputs, ..\build\Common.gmake, gcc
rem flags).  vbbs and ny2008 do carry a Makefile.win32 / Makefile.bor, but both
rem name a compiler and directories this tree has not had in twenty years.
set "NOWIN32=dgnlance freevote gac-sdk gac_bj gac_fc gac_wh ny2008 oxgen sde smurfcombat timeport top u32rr vbbs"
exit /b 0

rem --- Look a name up in either table -----------------------------------------
rem Sets FOUND to buildable, nowin32, or empty for an unknown name.
:lookup
set "FOUND="
for %%T in (%TARGETS%) do if /I "%%T"=="%~1" set "FOUND=buildable"
for %%T in (%NOWIN32%) do if /I "%%T"=="%~1" set "FOUND=nowin32"
exit /b 0

rem --- Pad a name out to 12 columns for the tables (or %2 columns) -----------
:pad
set "P=%~1            "
if "%~2"=="" ( set "PADDED=!P:~0,12!" ) else ( set "PADDED=!P:~0,%~2!" )
exit /b 0

rem --- --list ----------------------------------------------------------------
:list
echo Buildable targets:
for %%T in (%TARGETS%) do (
    call :pad "%%T"
    set "COL1=!PADDED!"
    call :pad "!KIND_%%T!" 8
    echo   !COL1! !PADDED! !DIR_%%T!
)
echo.
echo No Windows build ^(make^(1^) + libODoors trees -- use .\build.sh^):
for %%T in (%NOWIN32%) do echo   %%T
exit /b 0

rem --- Deploy ----------------------------------------------------------------
:deploy
if defined DOCLEAN goto deploy_alone
if defined DOALL goto deploy_alone
rem Check every name before installing anything.
if defined SELECTED for %%T in (%SELECTED%) do if not exist "%SRCDIR%\!DIR_%%T!\deploy.js" (
    1>&2 echo build.bat: '%%T' has no deploy.js -- install it by hand
    exit /b 2
)
call :find_jsexec
if not defined JSEXEC (
    1>&2 echo build.bat: jsexec.exe not found ^(set SBBSCTRL or SBBSEXEC, or add it to PATH^)
    exit /b 1
)
if defined QUIET if not exist "%LOGDIR%" mkdir "%LOGDIR%"
set "DEPLOYED="
set "SKIPPED="
set "DFAILED="
set "DLIST=%SELECTED%"
if not defined DLIST set "DLIST=%TARGETS%"
for %%T in (%DLIST%) do if exist "%SRCDIR%\!DIR_%%T!\deploy.js" call :deploy_one %%T
if not defined DEPLOYED set "DEPLOYED= none"
echo.
echo [deploy] Deployed: !DEPLOYED!
if defined SKIPPED echo [deploy] Not built:!SKIPPED!
if defined DFAILED echo [deploy] FAILED:   !DFAILED!
if defined QUIET   echo [deploy] Logs:      %LOGDIR%
if defined DFAILED exit /b 1
exit /b 0

:deploy_alone
1>&2 echo build.bat: deploy only installs what is already built; run it on its own
exit /b 2

rem --- Deploy one target -----------------------------------------------------
rem Looks for the build where deploy.js does: see door_built_candidates() in
rem exec\load\door_deploy.js.
:deploy_one
set "DT=%~1"
set "DD=%SRCDIR%\!DIR_%DT%!"
set "DEXE=!DT!.exe"
if /I "!DT!"=="syncconquer" set "DEXE=syncalert.exe"
set "BUILT="
for %%D in (build-msvc\Release build-msvc\Debug build\Release build\Debug build) do (
    if exist "!DD!\%%D\!DEXE!" set "BUILT=1"
)
if not defined BUILT (
    rem Only a door asked for by name has to be there.
    if defined SELECTED (
        1>&2 echo [deploy] !DT!: not built -- run build.bat !DT! first
        set "DFAILED=!DFAILED! !DT!"
    ) else (
        set "SKIPPED=!SKIPPED! !DT!"
    )
    exit /b 0
)
echo ==^> !DT!
if defined QUIET (
    "!JSEXEC!" "!DD!\deploy.js" <nul >"%LOGDIR%\!DT!.deploy.log" 2>&1
) else (
    "!JSEXEC!" "!DD!\deploy.js" <nul
)
if errorlevel 1 goto deploy_failed
if not errorlevel 0 goto deploy_failed
set "DEPLOYED=!DEPLOYED! !DT!"
exit /b 0
:deploy_failed
if defined QUIET call :tail "%LOGDIR%\!DT!.deploy.log" 15 1>&2
1>&2 echo ^<== !DT! FAILED
set "DFAILED=!DFAILED! !DT!"
exit /b 0

rem --- Locate jsexec: the install being deployed to, else PATH ---------------
:find_jsexec
set "JSEXEC="
if defined SBBSEXEC if exist "%SBBSEXEC%\jsexec.exe" set "JSEXEC=%SBBSEXEC%\jsexec.exe"
if defined JSEXEC exit /b 0
if defined SBBSCTRL if exist "%SBBSCTRL%\..\exec\jsexec.exe" set "JSEXEC=%SBBSCTRL%\..\exec\jsexec.exe"
if defined JSEXEC exit /b 0
for %%J in (jsexec.exe) do set "JSEXEC=%%~$PATH:J"
exit /b 0

rem --- Clean one target ------------------------------------------------------
:clean_target
set "CT=%~1"
if /I "!KIND_%CT%!"=="msbuild" (
    call :find_msbuild
    if defined MSBUILD (
        echo [build] !CT!: MSBuild /t:Clean in !DIR_%CT%!
        "!MSBUILD!" "%SRCDIR%\!DIR_%CT%!\!SLN_%CT%!" /nologo /v:q /t:Clean /p:Configuration=%SB_CONFIG% /p:Platform=x86 >nul 2>nul
    ) else (
        echo [build] !CT!: MSBuild not found, leaving !DIR_%CT%! alone
    )
    exit /b 0
)
set "CD_=%SRCDIR%\!DIR_%CT%!\build-msvc"
if exist "!CD_!" (
    echo [build] !CT!: removing !CD_!
    rmdir /S /Q "!CD_!"
) else (
    echo [build] !CT!: nothing to clean
)
exit /b 0

rem --- Locate MSBuild (edition probe order as elsewhere in this script) ------
rem Bin\amd64 (the 64-bit MSBuild) is preferred over Bin (the 32-bit one) for
rem the sake of the x64-hosted compiler clans.props selects: only a 64-bit
rem MSBuild can drive it through FileTracker, so only there do the Clans
rem projects get incremental builds. The 32-bit MSBuild is a working fallback,
rem it just recompiles everything every time.
:find_msbuild
set "MSBUILD="
for %%E in (Professional Enterprise Community BuildTools) do (
    if not defined MSBUILD (
        set "_M=C:\Program Files\Microsoft Visual Studio\2022\%%E\MSBuild\Current\Bin\amd64\MSBuild.exe"
        if exist "!_M!" set "MSBUILD=!_M!"
    )
)
for %%E in (Professional Enterprise Community BuildTools) do (
    if not defined MSBUILD (
        set "_M=C:\Program Files\Microsoft Visual Studio\2022\%%E\MSBuild\Current\Bin\MSBuild.exe"
        if exist "!_M!" set "MSBUILD=!_M!"
    )
)
exit /b 0

rem --- Build one target ------------------------------------------------------
rem Returns the door's own exit status, or 2 when there was nothing to run.
:build_target
set "BT=%~1"
set "BD=%SRCDIR%\!DIR_%BT%!"
if not exist "!BD!" (
    1>&2 echo [build] !BT!: SKIP -- !DIR_%BT%! does not exist
    exit /b 2
)
if /I "!KIND_%BT%!"=="bat" (
    if not exist "!BD!\build.bat" (
        1>&2 echo [build] !BT!: SKIP -- !DIR_%BT%!\build.bat does not exist
        exit /b 2
    )
    pushd "!BD!"
    call "!BD!\build.bat"
    set "SB_RC=!errorlevel!"
    popd
    exit /b !SB_RC!
)
if /I "!KIND_%BT%!"=="msbuild" (
    call :find_msbuild
    if not defined MSBUILD (
        1>&2 echo [build] !BT!: SKIP -- MSBuild.exe from VS 2022 not found
        exit /b 2
    )
    pushd "!BD!"
    "!MSBUILD!" "!BD!\!SLN_%BT%!" /nologo /m /v:m /p:Configuration=%SB_CONFIG% /p:Platform=x86
    set "SB_RC=!errorlevel!"
    popd
    exit /b !SB_RC!
)
1>&2 echo [build] !BT!: unknown kind '!KIND_%BT%!'
exit /b 2

rem --- Build one target, timed, and record the result ------------------------
:run_one
set "T=%~1"
echo ==^> !T! ^(!DIR_%T%!^)
call :now T0
if defined QUIET (
    call :build_target "!T!" >"%LOGDIR%\!T!.log" 2>&1
) else (
    call :build_target "!T!"
)
set "SB_RC=!errorlevel!"
call :now T1
set /a SECS=T1-T0
if !SECS! lss 0 set /a SECS+=86400
set /a NRES+=1
if "!SB_RC!"=="0" (
    set /a NPASS+=1
    set "RES_!NRES!=PASS !T! !SECS!"
    echo ^<== !T! OK ^(!SECS!s^)
) else (
    set /a NFAIL+=1
    set "RES_!NRES!=FAIL !T! !SECS!"
    1>&2 echo ^<== !T! FAILED ^(rc=!SB_RC!^)
    if defined QUIET (
        1>&2 echo --- tail of %LOGDIR%\!T!.log ---
        call :tail "%LOGDIR%\!T!.log" 15 1>&2
        1>&2 echo --------------------------------
    )
)
echo.
exit /b 0

rem --- Seconds since midnight (cmd has no seconds-since-epoch) ---------------
rem The hour is space-padded before noon, hence the :TIME: =0: substitution, and
rem every field is read as 1<field> so an 08 or 09 is not taken for octal.
:now
for /f "tokens=1-3 delims=:.," %%a in ("!TIME: =0!") do (
    set /a "%~1=((1%%a-100)*3600)+((1%%b-100)*60)+(1%%c-100)"
)
exit /b 0

rem --- Last N lines of a file ("more +N" skips N lines) ----------------------
rem Full paths, because a GNU find earlier in PATH would search the whole drive.
:tail
for /f %%N in ('%SystemRoot%\System32\find.exe /c /v "" ^< "%~1"') do set /a "_SKIP=%%N-%~2"
if !_SKIP! lss 0 set "_SKIP=0"
"%SystemRoot%\System32\more.com" +!_SKIP! "%~1"
exit /b 0

rem --- Refused arguments and --help ------------------------------------------
:no_x64
1>&2 echo build.bat: x64 is not a supported target for the doors ^(Win32 only: a
1>&2 echo build.bat: Win32 door runs on a Win64 Synchronet host too^). Three of the
1>&2 echo build.bat: modern doors refuse x64 outright; build the two that accept it
1>&2 echo build.bat: with their own script, e.g. syncdoom\build.bat x64.
exit /b 2

:no_debug
1>&2 echo build.bat: no Debug build -- none of the per-door build.bat scripts take
1>&2 echo build.bat: a "debug" argument, they are MSVC Release only.
exit /b 2

:usage
echo build.bat - Build every Win32-buildable door under src\doors from one
echo             command.  The *nix counterpart is build.sh.
echo.
echo   Usage:  build.bat                    ^(build every door, keep going on error^)
echo           build.bat syncdoom syncduke  ^(build only the named doors^)
echo           build.bat clean              ^(delete the build trees, then exit^)
echo           build.bat clean all          ^(delete the build trees, then build^)
echo           build.bat deploy             ^(install what is already built, then exit^)
echo           build.bat deploy syncdoom    ^(install only the named doors^)
echo           build.bat -l                 ^(list the targets and exit^)
echo           build.bat -q                 ^(quiet: log to .build-logs\win32\, show failures^)
exit /b 0
