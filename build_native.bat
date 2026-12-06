@echo off
chcp 65001 >nul
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build_native.ps1"
if %ERRORLEVEL% NEQ 0 pause
