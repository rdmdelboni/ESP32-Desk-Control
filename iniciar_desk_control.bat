@echo off
title ESP32 Desk Control Companion
cd /d "%~dp0companion"
".venv\Scripts\desk-control.exe"
if errorlevel 1 (
    echo.
    echo [ERRO] O companion foi encerrado com erro.
    pause
)
