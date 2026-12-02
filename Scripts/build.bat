@echo off
rem ============================================================================
rem TheChiBaCity - 全量编译（Gate 0 / 05 工程规范）
rem 只读 UE_ENGINE_ROOT，未设置时按 A(D:) -> B(F:) 顺序探测；不写死盘符。
rem 用法: build.bat [-pause]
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
    echo         请设置用户环境变量 UE_ENGINE_ROOT 指向 UE 5.6 根目录。
    if /I "%~1"=="-pause" pause
    exit /b 1
)

if not exist "%PROJECT_FILE%" (
    echo [ERROR] 找不到工程文件: %PROJECT_FILE%
    if /I "%~1"=="-pause" pause
    exit /b 1
)

echo [INFO] ENGINE_ROOT  = %ENGINE_ROOT%
echo [INFO] PROJECT_FILE = %PROJECT_FILE%
echo [INFO] 编译目标     = TheChiBaCityEditor Win64 Development

call "%ENGINE_ROOT%\Engine\Build\BatchFiles\Build.bat" TheChiBaCityEditor Win64 Development -project="%PROJECT_FILE%" -WaitMutex -NoHotReload -NoUBA
set "RESULT=%ERRORLEVEL%"

echo.
if "%RESULT%"=="0" (
    echo [OK] 编译成功，退出码 0
) else (
    echo [FAIL] 编译失败，退出码 %RESULT%
)

if /I "%~1"=="-pause" pause
exit /b %RESULT%
