@echo off
rem ============================================================================
rem TheChiBaCity - 无头回归 + SUDS 原生用例
rem 输出: Saved/TheChiBaCity/Regression_Summary.json（-TCRunRegression 由 GameMode BeginPlay 触发，
rem       避免 ExecCmds 在引擎初始化期执行导致挂死）
rem 用法: run_tests.bat [-pause]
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

echo [INFO] 运行 TC 回归套件 + SUDSTest
"%EDITOR_CMD%" "%PROJECT_FILE%" -game -nullrhi -unattended -nosplash -stdout -TCRunRegression
set "RESULT=%ERRORLEVEL%"

echo.
if "%RESULT%"=="0" (
    echo [OK] 回归退出码 0
) else (
    echo [FAIL] 回归退出码 %RESULT%
)

if /I "%~1"=="-pause" pause
exit /b %RESULT%
