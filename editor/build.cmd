@echo off
setlocal
pushd "%~dp0.." || exit /b 1
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
    echo Open the x64 Native Tools Command Prompt for Visual Studio.
    goto fail
)
call msvc.cmd
if errorlevel 1 goto fail
if not exist dist\editor mkdir dist\editor
if not exist dist\editor goto fail
if not exist dist\tools mkdir dist\tools
if not exist dist\tools goto fail
pushd native || goto fail
cl %compile% /bigobj /utf-8 /DNOMINMAX /DUNICODE /D_UNICODE /c /Fo..\dist\editor\ ..\editor\preview.cpp ..\editor\trace.cpp ..\editor\benchmark.cpp scene.cpp runtime.cpp world.cpp tools\mission_check.cpp events.cpp routes.cpp wac.cpp landscape.cpp
if errorlevel 1 goto failedbuild
popd
pushd dist\editor || goto fail
link /nologo %linkopts% /SUBSYSTEM:CONSOLE /OUT:benchmark.exe benchmark.obj scene.obj runtime.obj world.obj events.obj routes.obj wac.obj landscape.obj kernel32.lib user32.lib gdi32.lib winmm.lib
if errorlevel 1 goto failedbuild
link /nologo %linkopts% /SUBSYSTEM:CONSOLE /OUT:trace.exe trace.obj scene.obj runtime.obj world.obj events.obj routes.obj wac.obj landscape.obj kernel32.lib user32.lib gdi32.lib winmm.lib
if errorlevel 1 goto failedbuild
link /nologo %linkopts% /SUBSYSTEM:CONSOLE /OUT:preview.exe preview.obj runtime.obj world.obj kernel32.lib user32.lib gdi32.lib winmm.lib
if errorlevel 1 goto failedbuild
link /nologo %linkopts% /SUBSYSTEM:CONSOLE /OUT:..\tools\mission_check.exe mission_check.obj runtime.obj world.obj events.obj routes.obj wac.obj landscape.obj kernel32.lib user32.lib gdi32.lib winmm.lib
if errorlevel 1 goto failedbuild
popd
popd
exit /b 0
:failedbuild
popd
:fail
popd
exit /b 1
