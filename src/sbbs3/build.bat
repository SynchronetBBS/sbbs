@echo off
setlocal
rem *** Requires Microsoft Visual C++ 2022 ***
rem Builds with CMake, using MSBuild: the arguments are for msbuild, e.g.
rem   build.bat /p:Configuration=Release /t:jsexec
rem sbbs3.sln builds the same files without CMake.
call "%VS170COMNTOOLS%\VsMSBuildCmd.bat"
cd /d "%~dp0"
call ..\build\gitinfo.bat
set "CMAKE=%VSINSTALLDIR%Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" set CMAKE=cmake
rem host=x64: the compiler that runs as a 64-bit process, and so doesn't run out
rem of address space
"%CMAKE%" -S . -B msvc.Win32.cmake -G "Visual Studio 17 2022" -A Win32 -T host=x64 ^
	-DCMAKE_CONFIGURATION_TYPES="Debug;Release" ^
	"-DSBBS_EXE_DIR=msvc.Win32.exe.$<CONFIG>" "-DSBBS_LIB_DIR=msvc.Win32.dll.$<CONFIG>"
if errorlevel 1 goto error
msbuild msvc.Win32.cmake\SBBS3.sln /p:Platform="Win32" %*
if not errorlevel 1 exit /b 0
:error
echo. & echo !ERROR(s) occurred & exit /b 1
