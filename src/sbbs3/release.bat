@echo off
call ../build/gitinfo.bat
call "%~dp0build.bat" "/p:Configuration=Release" %*