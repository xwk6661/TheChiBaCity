@echo off
rem ============================================================================
rem TheChiBaCity - 无头启动冒烟（Gate 0）
rem 必须带 -unattended -nullrhi -nosplash，否则会停在 LiveCoding 等待循环。
rem 用法: run_headless.bat [-pause] [额外参数...]
rem ============================================================================
chcp 65001 >nul
setlocal enabledelayedexpansion

set "PROJECT_ROOT=%~dp0.."
for %%I in ("%PROJECT_ROOT%") do set "PROJECT_ROOT=%%~fI"
set "PROJECT_FILE=%PROJECT_ROOT%\TheChiBaCity.uproject"

set "ENGINE_ROOT=%UE_ENGINE_ROOT%"
if "%ENGINE_ROOT%"=="" if exist "D:\UnrealEngine\UE_5.6\Engine\Build\BatchFiles\Build.bat" set "ENGINE_ROOT=D:\UnrealEngine\UE_5.6"
if "%ENGINE_ROOT%"=="" if exist "F:\UnrealEngine\UE_5.6\Engine\Build\BatchFiles\Build.bat" set "ENGINE_ROOT=F:\UnrealEngine\UE_5.6"

if "%ENGINE_ROOT%"=="" (
    echo [ERROR] UE_ENGINE_ROOT 未设置，且未探测到 UE 5.6 安装目录。
    if /I "%~1"=="-pause" pause
    exit /b 1
)

set "EDITOR_CMD=%ENGINE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
if not exist "%EDITOR_CMD%" (
    echo [ERROR] 找不到 UnrealEditor-Cmd.exe: %EDITOR_CMD%
    if /I "%~1"=="-pause" pause
    exit /b 1
)

echo [INFO] 无头启动: %PROJECT_FILE%
"%EDITOR_CMD%" "%PROJECT_FILE%" -game -nullrhi -unattended -nosplash -stdout -ExecCmds="Quit"
set "RESULT=%ERRORLEVEL%"

echo.
if "%RESULT%"=="0" (
    echo [OK] 无头启动退出码 0
) else (
    echo [FAIL] 无头启动退出码 %RESULT%
)

if /I "%~1"=="-pause" pause
exit /b %RESULT%
