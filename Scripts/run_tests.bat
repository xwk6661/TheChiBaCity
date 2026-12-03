@echo off
rem ============================================================================
rem TheChiBaCity - TC regression + SUDSTest in one shot
rem Usage: run_tests.bat [-pause]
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

echo [INFO] RUN TC REGRESSION + SUDSTest
"%EDITOR_CMD%" "%PROJECT_FILE%" -game -nullrhi -unattended -nosplash -stdout -TCRunRegression
set "RESULT=%ERRORLEVEL%"

echo.
if "%RESULT%"=="0" (
    echo [OK] Regression exit code 0
) else (
    echo [FAIL] Regression exit code %RESULT%
)

if /I "%~1"=="-pause" pause
exit /b %RESULT%
