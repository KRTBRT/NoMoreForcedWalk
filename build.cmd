@echo off
rem Builds build\NoMoreForcedWalk.asi. Needs Visual Studio 2022 or its Build Tools with the C++ tools.
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (echo Visual Studio 2022 with the C++ tools was not found. & exit /b 1)
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS (echo Visual Studio 2022 with the C++ tools was not found. & exit /b 1)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist build mkdir build
rc /nologo /fo build\version.res src\version.rc || exit /b 1
cl /nologo /LD /O2 /std:c++17 /W4 /WX /MT /GR- /DNDEBUG /Fobuild\ src\NoMoreForcedWalk.cpp build\version.res ^
   /Fe:build\NoMoreForcedWalk.asi /link /NOIMPLIB /NOEXP /Brepro || exit /b 1
echo Built build\NoMoreForcedWalk.asi
