@echo off
setlocal
cd /d "%~sdp0"
set "src=%~sdp0."
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
set "PATH=C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
set _CL_=/Z7
set "deps="
if exist deps\JUCE-8.0.6\CMakeLists.txt set deps="-DFETCHCONTENT_SOURCE_DIR_JUCE=%src%\deps\JUCE-8.0.6" "-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=%src%\deps\googletest-1.15.2"
cmake -S "%src%" -B "%src%\build-v2" -G Ninja -DCMAKE_BUILD_TYPE=Release %deps%
if errorlevel 1 exit /b 1
cmake --build "%src%\build-v2" --parallel 5 --target CCDv2_VST3 CCDv2_Standalone CCDHost CCDPreview CCDTests CCDScan CCDFactory
