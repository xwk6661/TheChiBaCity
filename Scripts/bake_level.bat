@echo off
rem ============================================================================
rem TheChiBaCity - 关卡烘焙（Editor Python）
rem 铁律: 严禁 -nullrhi，否则材质/灯光贴图/StaticMesh 初始化失败。
rem 用法: bake_level.bat <脚本名，如 bake_vs_dockyard.py> [-pause]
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

if "%~1"=="" (
    echo [ERROR] 缺少脚本名参数。示例: bake_level.bat bake_vs_dockyard.py
    if /I "%~2"=="-pause" pause
    exit /b 1
)

set "SCRIPT_PATH=%PROJECT_ROOT%\Scripts\Levels\%~1"
if not exist "%SCRIPT_PATH%" (
    echo [ERROR] 找不到烘焙脚本: %SCRIPT_PATH%
    if /I "%~2"=="-pause" pause
    exit /b 1
)

set "EDITOR_CMD=%ENGINE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"

echo [INFO] 烘焙关卡脚本: %SCRIPT_PATH%
"%EDITOR_CMD%" "%PROJECT_FILE%" -ExecutePythonScript="%SCRIPT_PATH%" -unattended -nosplash -stdout
set "RESULT=%ERRORLEVEL%"

echo.
if "%RESULT%"=="0" (
    echo [OK] 烘焙退出码 0
) else (
    echo [FAIL] 烘焙退出码 %RESULT%
)

if /I "%~2"=="-pause" pause
exit /b %RESULT%
