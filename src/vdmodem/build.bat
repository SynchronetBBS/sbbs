@echo off
setlocal
rem *** Requires Microsoft Visual C++ 2022 ***
rem Builds with CMake, using MSBuild: the arguments are for msbuild, e.g.
rem   build.bat /p:Configuration=Release
call "%VS170COMNTOOLS%\VsMSBuildCmd.bat"
cd /d "%~dp0"
set "CMAKE=%VSINSTALLDIR%Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" set CMAKE=cmake
"%CMAKE%" -S . -B msvc.Win32.cmake -G "Visual Studio 17 2022" -A Win32 -T host=x64 ^
	-DCMAKE_CONFIGURATION_TYPES="Debug;Release" "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY:PATH=%CD%"
if errorlevel 1 goto error
msbuild msvc.Win32.cmake\SVDM.sln /p:Platform="Win32" %*
if not errorlevel 1 exit /b 0
:error
echo. & echo !ERROR(s) occurred & exit /b 1
