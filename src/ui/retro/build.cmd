@echo off
setlocal
cd /d "%~dp0..\..\.."
if not exist build-retro mkdir build-retro
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++20 /utf-8 /MD /DNDEBUG /DNOMINMAX /DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 /DJUCE_WEB_BROWSER=0 /DJUCE_USE_CURL=0 /I deps\JUCE-8.0.6\modules src\ui\retro\Lab.cpp /Fobuild-retro\Lab.obj /Febuild-retro\RetroLab.exe /link "build-v2\CCDv2_artefacts\Release\CCD v2_SharedCode.lib" kernel32.lib user32.lib gdi32.lib winspool.lib shell32.lib ole32.lib oleaut32.lib uuid.lib comdlg32.lib advapi32.lib
if errorlevel 1 exit /b 1
build-retro\RetroLab.exe --test
exit /b %errorlevel%
