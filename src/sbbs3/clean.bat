@echo off
setlocal
call "%~dp0build.bat" /t:Clean
call "%~dp0release.bat" /t:Clean