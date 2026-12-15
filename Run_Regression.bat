@echo off
chcp 65001 >nul
setlocal
echo ================================================================
echo   TheChiBaCity 无头回归 (Headless Regression)
echo   逻辑回归 + SUDS 用例，输出 Regression_Summary.json
echo ================================================================

if not defined UE_ENGINE_ROOT (
    if exist "D:\UnrealEngine\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" (
        set "UE_ENGINE_ROOT=D:\UnrealEngine\UE_5.9"
    ) else if exist "F:\UnrealEngine\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" (
        set "UE_ENGINE_ROOT=F:\UnrealEngine\UE_5.9"
    ) else (
        echo [ERROR] 未找到 UE 5.9，请设置用户环境变量 UE_ENGINE_ROOT
        if /I "%~1"=="-pause" pause
        exit /b 1
    )
)

set "ENGINE_CMD=%UE_ENGINE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
set "PROJECT_PATH=%~dp0TheChiBaCity.uproject"

rem 先过 .sud 对话脚本 Lint（毫秒级），再启动引擎跑逻辑回归
where python >nul 2>nul
if errorlevel 1 (
    echo [WARN] 未找到 python，跳过 .sud 对话脚本 Lint
) else (
    python "%~dp0Scripts\lint_suds.py"
    if errorlevel 1 (
        echo [FAIL] .sud 对话脚本 Lint 未通过，回归中止
        exit /b 5
    )
)

echo [运行] TC 回归套件（规则数学 / 吸格 / 存档 / 关卡烘焙）
"%ENGINE_CMD%" "%PROJECT_PATH%" -game -nullrhi -unattended -nosplash -stdout -TCRunRegression
set "RESULT=%ERRORLEVEL%"

echo.
echo [摘要] Saved\TheChiBaCity\Regression_Summary.json
if exist "%~dp0Saved\TheChiBaCity\Regression_Summary.json" (
    type "%~dp0Saved\TheChiBaCity\Regression_Summary.json"
)

if not "%RESULT%"=="0" (
    echo.
    echo [FAIL] 回归失败，退出码 %RESULT%
    if /I "%~1"=="-pause" pause
)
exit /b %RESULT%
