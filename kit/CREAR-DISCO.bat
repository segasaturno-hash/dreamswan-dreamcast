@echo off
rem DreamSwan - drag your files, folders or compressed files onto this file / arrastra tus ficheros, carpetas o comprimidos encima
title DreamSwan - Dreamcast disc maker
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0herramientas\crear-disco.ps1" %*
echo.
pause
