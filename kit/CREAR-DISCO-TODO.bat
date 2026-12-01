@echo off
rem DreamSwan - same as CREAR-DISCO.bat but keeps EVERY file (no filtering of duplicates) / igual pero se queda con TODO
title DreamSwan - Dreamcast disc maker (everything / todo)
set DREAMSWAN_TODO=1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0herramientas\crear-disco.ps1" %*
echo.
pause
