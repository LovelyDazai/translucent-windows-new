@echo off
cd /d "%~dp0"
taskkill /IM TranslucentWindowsNew.exe /F >nul 2>&1
if exist bin\TranslucentWindowsNew.exe (
    start "" bin\TranslucentWindowsNew.exe --config "%~dp0config.yaml"
) else (
    echo [Error] bin\TranslucentWindowsNew.exe not found. Please run build.bat first.
    pause
)
