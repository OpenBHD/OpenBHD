@echo off
setlocal
pushd "%~dp0" || exit /b 1
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
    echo Open the x64 Native Tools Command Prompt for Visual Studio and run build.cmd.
    goto fail
)
call msvc.cmd
if errorlevel 1 (
    popd
    exit /b 2
)
if not exist "dist\native" mkdir "dist\native"
if not exist "dist\native" goto fail
pushd "dist\native" || goto fail
if defined GITHUB_ACTIONS (
    python -B "..\..\weapons\finishes.py"
) else (
    py -3 -B "..\..\weapons\finishes.py"
)
if errorlevel 1 goto resource_error
rc.exe /nologo /fo weapon_finish.res "..\..\native\weapon_finish.rc"
if errorlevel 1 goto resource_error
popd
pushd native || goto fail
cl.exe %compile% /bigobj /utf-8 /DNOMINMAX /DUNICODE /D_UNICODE /Fo..\dist\native\ @client.rsp ..\dist\native\weapon_finish.res /link %linkopts% /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup /OUT:..\dist\native\BHD64.exe kernel32.lib user32.lib gdi32.lib comdlg32.lib winmm.lib ws2_32.lib
if errorlevel 1 goto resource_error
copy /y Enhanced.cmd ..\dist\native\ >nul
if errorlevel 1 goto resource_error
popd
echo Built dist\native\BHD64.exe
popd
exit /b 0

:resource_error
popd
:fail
popd
exit /b 1
