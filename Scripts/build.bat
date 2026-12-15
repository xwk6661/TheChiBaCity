@echo off
rem ============================================================================
rem TheChiBaCity - full build (Gate 0 / docs/05)
rem Reads UE_ENGINE_ROOT only; falls back to D: then F:. Never hardcodes a drive.
rem Usage: build.bat [-pause]
rem ============================================================================
chcp 936 >nul
setlocal enabledelayedexpansion

set "PROJECT_ROOT=%~dp0.."
for %%I in ("%PROJECT_ROOT%") do set "PROJECT_ROOT=%%~fI"
set "PROJECT_FILE=%PROJECT_ROOT%\TheChiBaCity.uproject"

set "ENGINE_ROOT=%UE_ENGINE_ROOT%"
if "%ENGINE_ROOT%"=="" if exist "D:\UnrealEngine\UE_5.9\Engine\Build\BatchFiles\Build.bat" set "ENGINE_ROOT=D:\UnrealEngine\UE_5.9"
if "%ENGINE_ROOT%"=="" if exist "F:\UnrealEngine\UE_5.9\Engine\Build\BatchFiles\Build.bat" set "ENGINE_ROOT=F:\UnrealEngine\UE_5.9"

if "%ENGINE_ROOT%"=="" (
    echo [ERROR] UE_ENGINE_ROOT is not set and UE 5.9 was not detected.
    echo         Please set user env UE_ENGINE_ROOT to the UE 5.9 root.
    if /I "%~1"=="-pause" pause
    exit /b 1
)

if not exist "%PROJECT_FILE%" (
    echo [ERROR] Project file not found: %PROJECT_FILE%
    if /I "%~1"=="-pause" pause
    exit /b 1
)

echo [INFO] ENGINE_ROOT  = %ENGINE_ROOT%
echo [INFO] PROJECT_FILE = %PROJECT_FILE%
echo [INFO] TARGET       = TheChiBaCityEditor Win64 Development

call "%ENGINE_ROOT%\Engine\Build\BatchFiles\Build.bat" TheChiBaCityEditor Win64 Development -project="%PROJECT_FILE%" -WaitMutex -NoHotReload -NoUBA
set "RESULT=%ERRORLEVEL%"

echo.
if "%RESULT%"=="0" (
    echo [OK] Build succeeded, exit code 0
) else (
    echo [FAIL] Build failed, exit code %RESULT%
)

if /I "%~1"=="-pause" pause
exit /b %RESULT%
