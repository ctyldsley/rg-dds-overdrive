@echo off
title RG DDS Setup
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0rgdds-setup.ps1" %*
echo.
pause
