@echo off
cd /d "%~dp0"

if not exist "helper\model" (
    echo The offline model is not set up yet. Run helper\setup_helper.bat first.
    pause
    exit /b 1
)

REM Start the offline translation helper in a minimized window
start "LensTL helper" /min "helper\.venv\Scripts\python.exe" "helper\server.py"

REM Give the model a few seconds to load
timeout /t 5 /nobreak >nul

REM Run LensTL and wait until it exits
start /wait "" "LensTL.exe"

REM Close the helper again
taskkill /f /t /fi "WINDOWTITLE eq LensTL helper*" >nul 2>&1
