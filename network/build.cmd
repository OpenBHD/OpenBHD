@echo off
setlocal
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
    echo Run this script in the x64 Native Tools Command Prompt for Visual Studio.
    exit /b 1
)
pushd "%~dp0" || exit /b 1
call ..\msvc.cmd
if errorlevel 1 (
    popd
    exit /b 2
)
if not exist "..\dist" mkdir "..\dist"
cl.exe %compile% /DNOMINMAX /Fo..\dist\ main.cpp discovery.cpp /Fe..\dist\bhd-lan.exe /link %linkopts% ws2_32.lib
set "result=%errorlevel%"
popd
exit /b %result%
