@echo off
cd /d "%~dp0"
if not exist bin\TranslucentWindowsNew.exe (
    echo [Error] bin\TranslucentWindowsNew.exe not found. Please run build.bat first.
    pause
    exit /b 1
)
powershell -NoProfile -Command "Start-Process -FilePath '%~dp0bin\TranslucentWindowsNew.exe' -ArgumentList '--config','%~dp0config.yaml' -WorkingDirectory '%~dp0' -Verb RunAs"
