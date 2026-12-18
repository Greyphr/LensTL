@echo off
setlocal
cd /d "%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0install_lensTl.ps1"
set "RC=%ERRORLEVEL%"
echo.
if "%RC%"=="0" (
    echo LensTL setup finished successfully.
) else (
    echo LensTL setup finished with errors ^(exit code %RC%^). Read the messages above.
)
pause
exit /b %RC%
