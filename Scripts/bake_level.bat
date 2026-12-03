@echo off
rem ============================================================================
rem TheChiBaCity - level bake via Editor Python (NEVER pass -nullrhi)
rem Usage: bake_level.bat <script_name.py> [-pause]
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

if "%~1"=="" (
    echo [ERROR] Missing script argument. Example: bake_level.bat bake_vs_dockyard.py
    if /I "%~2"=="-pause" pause
    exit /b 1
)

set "SCRIPT_PATH=%PROJECT_ROOT%\Scripts\Levels\%~1"
if not exist "%SCRIPT_PATH%" (
    echo [ERROR] Bake script not found: %SCRIPT_PATH%
    if /I "%~2"=="-pause" pause
    exit /b 1
)

set "EDITOR_CMD=%ENGINE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"

echo [INFO] BAKE SCRIPT  = %SCRIPT_PATH%
"%EDITOR_CMD%" "%PROJECT_FILE%" -ExecutePythonScript="%SCRIPT_PATH%" -unattended -nosplash -stdout
set "RESULT=%ERRORLEVEL%"

echo.
if "%RESULT%"=="0" (
    echo [OK] Bake exit code 0
) else (
    echo [FAIL] Bake exit code %RESULT%
)

if /I "%~2"=="-pause" pause
exit /b %RESULT%
