@echo off
setlocal
rem *** Requires Microsoft Visual C++ 2022 ***
rem Builds with CMake, using MSBuild: the arguments are for msbuild, e.g.
rem   build.bat /p:Configuration=Release /p:WITH_DMODEM=1
rem These are for CMake: WITH_DMODEM, CRYPTO_BACKEND, BotanRoot, OpenSSLRoot
set "MSBUILD_ARGS=%*"
:args
if "%~1"=="" goto configure
for /f "tokens=1* delims==" %%a in ("%~1") do (
	for %%v in (WITH_DMODEM CRYPTO_BACKEND BotanRoot OpenSSLRoot) do (
		for %%s in (/ -) do (
			if /i "%%a"=="%%sp:%%v" if "%%b"=="" (set "%%v=%~2") else (set "%%v=%%b")
		)
	)
)
shift /1
goto args
:configure
if not defined WITH_DMODEM set WITH_DMODEM=0
set "ROOTS="
if defined BotanRoot set ROOTS="-DBotan_ROOT:PATH=%BotanRoot%"
if defined OpenSSLRoot set ROOTS=%ROOTS% "-DOPENSSL_ROOT_DIR:PATH=%OpenSSLRoot%"
call "%VS170COMNTOOLS%\VsMSBuildCmd.bat"
cd /d "%~dp0"
set "CMAKE=%VSINSTALLDIR%Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" set CMAKE=cmake
rem Not using the libraries that the last build found, which may differ
"%CMAKE%" -S . -B msvc.Win32.cmake -G "Visual Studio 17 2022" -A Win32 -T host=x64 ^
	-UBotan_* -UOPENSSL_* -ULIB_EAY_* -USSL_EAY_* ^
	-DCMAKE_CONFIGURATION_TYPES="Debug;Release" "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY:PATH=%CD%" ^
	-DWITH_DMODEM=%WITH_DMODEM% "-DCRYPTO_BACKEND=%CRYPTO_BACKEND%" %ROOTS%
if errorlevel 1 goto error
msbuild msvc.Win32.cmake\SExPOTS.sln /p:Platform="Win32" %MSBUILD_ARGS%
if not errorlevel 1 exit /b 0
:error
echo. & echo !ERROR(s) occurred & exit /b 1
