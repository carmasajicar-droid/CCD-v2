@echo off
setlocal
cd /d "%~dp0"
set "library=%LOCALAPPDATA%\CCD_v2\Samples"
if not "%~1"=="" set "library=%~1"
if not exist "%library%\" (
 echo Samples folder missing. Drop the Samples folder on this file.
 pause
 exit /b 1
)
CCDScan.exe "%library%" "%LOCALAPPDATA%\CCD_v2\Database"
set "scanStatus=%errorlevel%"
if %scanStatus% equ 1 goto done
pwsh.exe -NoProfile -File "%~dp0tools\report.ps1" -Database "%LOCALAPPDATA%\CCD_v2\Database" -Output "%LOCALAPPDATA%\CCD_v2\Report.html"
:done
pause
exit /b %scanStatus%
