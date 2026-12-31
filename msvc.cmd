@echo off
rem Called from both build scripts inside setlocal.
if not defined BHD_BUILD set "BHD_BUILD=release"
if /i "%BHD_BUILD%"=="release" (
    set "compile=/O2 /GL /Gy /Gw /MT /DNDEBUG"
    set "linkopts=/LTCG /OPT:REF,ICF"
) else if /i "%BHD_BUILD%"=="debug" (
    set "compile=/Od /Z7 /RTC1 /MTd"
    set "linkopts=/DEBUG:FULL /OPT:NOREF,NOICF"
) else (
    echo BHD_BUILD must be release or debug 1>&2
    exit /b 2
)
set "compile=/nologo /std:c++17 /EHsc /GS /guard:cf /fp:precise %compile%"
set "linkopts=/INCREMENTAL:NO /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /GUARD:CF %linkopts%"
exit /b 0
