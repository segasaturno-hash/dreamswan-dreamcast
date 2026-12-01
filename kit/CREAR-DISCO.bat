@echo off
rem DreamSwan - arrastra tu ROM de WonderSwan (.ws / .wsc), varias o una carpeta encima de este fichero
title DreamSwan - crear disco de Dreamcast
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0herramientas\crear-disco.ps1" %*
echo.
pause
