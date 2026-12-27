@echo off
setlocal
rem *** Requires Microsoft Visual C++ 2022 ***
rem Builds dpoker, sbj and tbd, each program in its own directory. The arguments
rem are for msbuild, e.g.
rem   build.bat /p:Configuration=Debug /t:sbj
call "%VS170COMNTOOLS%\VsMSBuildCmd.bat"
cd /d "%~dp0"
set "CMAKE=%VSINSTALLDIR%Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" set CMAKE=cmake
"%CMAKE%" -S . -B msvc.Win32.cmake -G "Visual Studio 17 2022" -A Win32 -T host=x64 ^
	"-DCMAKE_CONFIGURATION_TYPES=Release;Debug"
if errorlevel 1 goto error
msbuild msvc.Win32.cmake\xtrn.sln /p:Configuration=Release /p:Platform="Win32" %*
if not errorlevel 1 exit /b 0
:error
echo. & echo !ERROR(s) occurred & exit /b 1
