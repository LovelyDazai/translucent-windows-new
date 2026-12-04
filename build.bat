@echo off
setlocal
set MSVC=C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Tools\MSVC\14.29.30133
set KIT=C:\Program Files (x86)\Windows Kits\10
set KITV=10.0.26100.0
set PATH=%MSVC%\bin\Hostx64\x64;%KIT%\bin\%KITV%\x64;%PATH%
set INCLUDE=%MSVC%\include;%KIT%\Include\%KITV%\ucrt;%KIT%\Include\%KITV%\shared;%KIT%\Include\%KITV%\um;%KIT%\Include\%KITV%\winrt;%KIT%\Include\%KITV%\cppwinrt
set LIB=%MSVC%\lib\x64;%KIT%\Lib\%KITV%\ucrt\x64;%KIT%\Lib\%KITV%\um\x64

pushd "%~dp0"
if not exist bin mkdir bin
if not exist build\obj mkdir build\obj
if not exist dist mkdir dist

echo [1/5] Ensuring application icon assets\app.ico...
if not exist assets\app.ico (
    cl /nologo /O2 /EHsc /std:c++17 /W4 /utf-8 /DUNICODE /D_UNICODE /Fo:build\obj\ tools\gen_icon.cpp /Fe:build\gen_icon.exe /link /NOLOGO /SUBSYSTEM:CONSOLE ole32.lib d2d1.lib windowscodecs.lib
    if errorlevel 1 (
        popd
        exit /b 1
    )
    build\gen_icon.exe
    if errorlevel 1 (
        popd
        exit /b 1
    )
)

echo [2/5] Compiling application resources...
rc /nologo /Isrc /fo build\obj\app.res src\app.rc
if errorlevel 1 (
    popd
    exit /b 1
)

echo [3/5] Building bin\TranslucentWindowsNew.exe...
if exist bin\TranslucentWindowsNew.exe (
    del /f /q bin\TranslucentWindowsNew.exe >nul 2>nul
)
if exist bin\TranslucentWindowsNew.exe (
    ren bin\TranslucentWindowsNew.exe TranslucentWindowsNew.prev_%RANDOM%.exe
    if errorlevel 1 (
        popd
        exit /b 1
    )
)
cl /nologo /O2 /EHsc /std:c++17 /W4 /utf-8 /DUNICODE /D_UNICODE /Isrc /Fo:build\obj\ src\main.cpp src\config.cpp src\config_writer.cpp src\autostart.cpp src\settings_ui.cpp src\wallpaper_engine.cpp src\glass_compositor.cpp src\window_manager.cpp build\obj\app.res /Fe:bin\TranslucentWindowsNew.exe /link /NOLOGO /SUBSYSTEM:WINDOWS user32.lib gdi32.lib shell32.lib advapi32.lib ole32.lib comctl32.lib comdlg32.lib uxtheme.lib shlwapi.lib windowscodecs.lib d3d11.lib dxgi.lib d2d1.lib dcomp.lib dwmapi.lib dxguid.lib
if errorlevel 1 (
    popd
    exit /b 1
)

echo [4/5] Building bin\pane_verify.exe...
cl /nologo /O2 /EHsc /std:c++17 /W4 /utf-8 /DUNICODE /D_UNICODE /Isrc /Fo:build\obj\ test\pane_verify.cpp src\config.cpp src\wallpaper_engine.cpp src\glass_compositor.cpp src\window_manager.cpp /Fe:bin\pane_verify.exe /link /NOLOGO /SUBSYSTEM:CONSOLE user32.lib gdi32.lib shell32.lib advapi32.lib ole32.lib windowscodecs.lib d3d11.lib dxgi.lib d2d1.lib dcomp.lib dwmapi.lib dxguid.lib
if errorlevel 1 (
    popd
    exit /b 1
)

echo [5/5] Building dist\TranslucentWindowsNew-Setup.exe...
rc /nologo /Isrc /fo build\obj\setup.res installer\setup.rc
if errorlevel 1 (
    popd
    exit /b 1
)
if exist dist\TranslucentWindowsNew-Setup.exe (
    del /f /q dist\TranslucentWindowsNew-Setup.exe >nul 2>nul
)
cl /nologo /O2 /EHsc /std:c++17 /W4 /utf-8 /DUNICODE /D_UNICODE /Isrc /Fo:build\obj\ installer\setup.cpp build\obj\setup.res /Fe:dist\TranslucentWindowsNew-Setup.exe /link /NOLOGO /SUBSYSTEM:WINDOWS user32.lib gdi32.lib shell32.lib advapi32.lib ole32.lib uuid.lib comctl32.lib uxtheme.lib shlwapi.lib dwmapi.lib windowscodecs.lib
if errorlevel 1 (
    popd
    exit /b 1
)

echo Build succeeded.
popd
exit /b 0
