@echo off
setlocal
pushd "%~dp0..\.." || exit /b 1
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
    echo Open the x64 Native Tools Command Prompt for Visual Studio.
    goto fail
)
call msvc.cmd
if errorlevel 1 goto fail
if not exist dist\tools mkdir dist\tools
if not exist dist\tools goto fail
pushd native || goto fail
set "out=..\dist\tools"
cl %compile% /bigobj /utf-8 /DNOMINMAX /DUNICODE /D_UNICODE /c /Fo%out%\ runtime.cpp events.cpp routes.cpp wac.cpp landscape.cpp scene.cpp world.cpp tools\mission_check.cpp trace_save.cpp compare_events.cpp
if errorlevel 1 goto failedbuild
popd
pushd dist\tools || goto fail
for %%T in (mission_check trace_save compare_events) do (
    link /nologo %linkopts% /SUBSYSTEM:CONSOLE /OUT:%%T.exe %%T.obj runtime.obj events.obj routes.obj wac.obj landscape.obj scene.obj world.obj kernel32.lib user32.lib gdi32.lib winmm.lib
    if errorlevel 1 goto failedbuild
)
popd
popd
exit /b 0
:failedbuild
popd
:fail
popd
exit /b 1
