@echo off
setlocal
if "%OPENBHD_REPORTS%"=="0" set "CL=/DOPENBHD_NO_REPORTS %CL%"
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
set "python_cmd=py -3"
if defined GITHUB_ACTIONS set "python_cmd=python"
set "vk_sources="
set "vk_link="
if "%BHD_VULKAN%"=="1" call :vulkan
if errorlevel 1 goto fail
pushd "dist\native" || goto fail
%python_cmd% -B "..\..\weapons\finishes.py"
if errorlevel 1 goto resource_error
rc.exe /nologo /fo weapon_finish.res "..\..\native\weapon_finish.rc"
if errorlevel 1 goto resource_error
popd
pushd native || goto fail
cl.exe %compile% /bigobj /utf-8 /DNOMINMAX /DUNICODE /D_UNICODE /Fo..\dist\native\ @client.rsp %vk_sources% ..\dist\native\weapon_finish.res /link %linkopts% /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup /OUT:..\dist\native\BHD64.exe kernel32.lib user32.lib gdi32.lib comdlg32.lib winmm.lib ws2_32.lib shell32.lib ole32.lib uuid.lib %vk_link%
if errorlevel 1 goto resource_error
copy /y Enhanced.cmd ..\dist\native\ >nul
if errorlevel 1 goto resource_error
popd
if "%BHD_VULKAN%"=="1" (
    copy /y "%sdk%\lib\x64\SDL3.dll" dist\native\ >nul || goto fail
    copy /y "%sdk%\LICENSE.txt" dist\native\SDL3-LICENSE.txt >nul || goto fail
)
echo Built dist\native\BHD64.exe
popd
exit /b 0

:resource_error
popd
:fail
popd
exit /b 1

:vulkan
if not defined OPENBHD_RENDERER set "OPENBHD_RENDERER=%CD%\..\OpenBHD-Renderer"
set "sdk=%CD%\dist\vulkan-msvc\SDL3"
set "shader_compiler=%CD%\dist\vulkan-msvc\bin\glslang.exe"
if not exist "%shader_compiler%" (
    echo Run py -3 native\fetch_vulkan_msvc.py first. 1>&2
    exit /b 1
)
%python_cmd% -B "%OPENBHD_RENDERER%\tools\native_shaders.py" dist\native --compiler "%shader_compiler%"
if errorlevel 1 exit /b 1
set "gpu=%OPENBHD_RENDERER%\src\native"
set vk_sources=/DBHD_VULKAN /DSDL_MAIN_HANDLED /I"..\dist\native" /I"%gpu%" /I"%sdk%\include" "%gpu%\presenter.cpp" "%gpu%\geometry.cpp"
set vk_link="%sdk%\lib\x64\SDL3.lib"
exit /b 0
