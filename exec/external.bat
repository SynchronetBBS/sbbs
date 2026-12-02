REM Drives are mapped by the dosemu command line in exec/dosemu.ini:
REM D: = node dir, E: = xtrn dir, F: = ctrl dir, G: = data dir, H: = exec dir

E:

REM Switch to startup dir, unless its not defined
REM If not defined, go to node dir (external editors use this)
IF "%STARTDIR%"=="" D:
IF NOT "%STARTDIR%"=="" CD %STARTDIR%

REM Optionally call emusetup.bat or put that stuff here for global (in NOEMU)
REM Looks in startup dir, then ctrl dir
IF EXIST EMUSETUP.BAT GOTO EMULOCAL
IF EXIST F:\EMUSETUP.BAT GOTO EMUGLOBAL
GOTO NOEMU

:EMULOCAL
CALL EMUSETUP.BAT
GOTO EXEC

:EMUGLOBAL
CALL F:\EMUSETUP.BAT
GOTO EXEC

:NOEMU
@set PATH=%PATH%;E:\dosutils;H:\dosutils
REM FOSSIL driver: dosemu2's built-in fossil.com, or x00/bnu from DOSUTILS
IF "$RUNTYPE" == "FOSSIL" fossil.com >NUL
rem IF "$RUNTYPE" == "FOSSIL" bnu.com /P1 /L0=11520 >NUL
rem IF "$RUNTYPE" == "FOSSIL" x00.exe eliminate >NUL

GOTO EXEC

:EXEC
$CMDLINE

IF NOT "%1" == "TEST" exitemu


