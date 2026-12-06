@echo off
rem ================================================================
rem  Collect playtest evidence into Saved\Playtest_<timestamp>\
rem  Pure ASCII output (cmd parses .bat with OEM codepage).
rem ================================================================
setlocal enabledelayedexpansion

set "ROOT=%~dp0.."
pushd "%ROOT%"

rem Use %DATE%/%TIME% (no WMIC: it is on the security blacklist on dev machines)
rem Keep only the date part: some locales append weekday names after a space
set "STAMP=%DATE:~0,10%_%TIME:~0,8%"
set "STAMP=%STAMP: =0%"
set "STAMP=%STAMP:/=-%"
set "STAMP=%STAMP::=-%"
set "STAMP=%STAMP:,=-%"
set "STAMP=%STAMP:.=-%"
set "OUT=Saved\Playtest_%STAMP%"

if not exist "%OUT%" mkdir "%OUT%"

echo [1/3] copy logs
if exist "Saved\Logs" (
    xcopy "Saved\Logs\*.log" "%OUT%\Logs\" /I /Y /Q >nul
) else (
    echo       no Saved\Logs found - did you launch with -log?
)

echo [2/3] copy summaries
if exist "Saved\TheChiBaCity\Regression_Summary.json" copy /Y "Saved\TheChiBaCity\Regression_Summary.json" "%OUT%\" >nul
if exist "Saved\TheChiBaCity\Probe_Summary.json" copy /Y "Saved\TheChiBaCity\Probe_Summary.json" "%OUT%\" >nul
if exist "Saved\Screenshots\L_VS_DockyardGate" (
    xcopy "Saved\Screenshots\L_VS_DockyardGate\*.png" "%OUT%\Probes\" /I /Y /Q >nul
)

echo [3/3] snapshot build info
if exist ".git" (
    git rev-parse --short HEAD > "%OUT%\git_head.txt" 2>nul
    git status --porcelain >> "%OUT%\git_head.txt" 2>nul
)

echo.
echo Done: %OUT%
echo Please send this folder back together with the filled M2 playtest checklist.
popd
if /I "%~1"=="-pause" pause
