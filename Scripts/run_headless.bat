@echo off
rem ============================================================================
rem TheChiBaCity - headless smoke run (Gate 0)
rem Must pass -unattended -nullrhi -nosplash, otherwise it hangs at LiveCoding.
rem Usage: run_headless.bat [-pause] [extra args...]
rem ============================================================================
chcp 936 >nul
setlocal enabledelayedexpansion

set "PROJECT_ROOT=%~dp0.."
for %%I in ("%PROJECT_ROOT%") do set "PROJECT_ROOT=%%~fI"
set "PROJECT_FILE=%PROJECT_ROOT%\TheChiBaCity.uproject"

set "ENGINE_ROOT=%UE_ENGINE_ROOT%"
if "%ENGINE_ROOT%"=="" if exist "D:\UnrealEngine\UE_5.6\Engine\Build\BatchFiles\Build.bat" set "ENGINE_ROOT=D:\UnrealEngine\UE_5.6"
if "%ENGINE_ROOT%"=="" if exist "F:\UnrealEngine\UE_5.6\Engine\Build\BatchFiles\Build.bat" set "ENGINE_ROOT=F:\UnrealEngine\UE_5.6"

if "%ENGINE_ROOT%"=="" (
    echo [ERROR] UE_ENGINE_ROOT is not set and UE 5.6 was not detected.
    if /I "%~1"=="-pause" pause
    exit /b 1
)

set "EDITOR_CMD=%ENGINE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
if not exist "%EDITOR_CMD%" (
    echo [ERROR] UnrealEditor-Cmd.exe not found: %EDITOR_CMD%
    if /I "%~1"=="-pause" pause
    exit /b 1
)

echo [INFO] HEADLESS RUN = %PROJECT_FILE%
"%EDITOR_CMD%" "%PROJECT_FILE%" -game -nullrhi -unattended -nosplash -stdout -ExecCmds="Quit"
set "RESULT=%ERRORLEVEL%"

echo.
if "%RESULT%"=="0" (
    echo [OK] Headless exit code 0
) else (
    echo [FAIL] Headless exit code %RESULT%
)

if /I "%~1"=="-pause" pause
exit /b %RESULT%
