@echo off
cd /d "%~dp0"

where python >nul 2>&1
if errorlevel 1 (
    echo Python was not found. Install Python 3.11 or 3.12 from python.org and tick "Add python.exe to PATH", then run this again.
    pause
    exit /b 1
)

echo Creating virtual environment...
python -m venv .venv || goto :fail
call .venv\Scripts\activate.bat

echo Installing packages (this downloads a few hundred MB)...
python -m pip install --upgrade pip || goto :fail
pip install -r requirements.txt || goto :fail

echo Downloading and converting the translation model...
python setup_model.py || goto :fail

echo.
echo Setup complete. Start LensTL with run_lensTL.bat
pause
exit /b 0

:fail
echo.
echo Setup failed. Read the messages above for the reason.
pause
exit /b 1
