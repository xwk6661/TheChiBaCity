@echo off
chcp 65001 >nul
setlocal
echo ================================================================
echo   TheChiBaCity 多机位视觉探针 (Visual Probes)
echo   独立视口自动遍历 6 个探针机位截图，约 15 秒后自动退出
echo ================================================================
echo   输出目录: Saved\Screenshots\L_VS_DockyardGate\
echo   用途: 捕捉自动化无法发现的穿模/浮空/陷地/遮挡/构图问题
echo   通道: SceneCapture2D -^> RenderTarget -^> PNG（视口截图在部分环境返回全黑/纯绿）
echo   门禁: 每张图做平均亮度判定（默认 12 ~ 210），近黑 / 过曝帧按失败退出
echo   摘要: Saved\Screenshots\L_VS_DockyardGate\Probe_Summary.json
echo ================================================================

if not defined UE_ENGINE_ROOT (
    if exist "D:\UnrealEngine\UE_5.6\Engine\Binaries\Win64\UnrealEditor.exe" (
        set "UE_ENGINE_ROOT=D:\UnrealEngine\UE_5.6"
    ) else if exist "F:\UnrealEngine\UE_5.6\Engine\Binaries\Win64\UnrealEditor.exe" (
        set "UE_ENGINE_ROOT=F:\UnrealEngine\UE_5.6"
    ) else (
        echo [ERROR] 未找到 UE 5.6，请设置用户环境变量 UE_ENGINE_ROOT
        if /I "%~1"=="-pause" pause
        exit /b 1
    )
)

set "ENGINE_EXE=%UE_ENGINE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe"
set "PROJECT_PATH=%~dp0TheChiBaCity.uproject"
set "SHOT_DIR=%~dp0Saved\Screenshots\L_VS_DockyardGate"

if exist "%SHOT_DIR%" (
    del /Q "%SHOT_DIR%\*.png" 2>NUL
)

echo [启动探针] 1280x720 视口，逐机位截图 ...
"%ENGINE_EXE%" "%PROJECT_PATH%" -game -windowed -ResX=1280 -ResY=720 -TCVisualProbes -TCSceneCapture -log
set "RESULT=%ERRORLEVEL%"

echo.
if "%RESULT%"=="0" (
    echo [完成] 探针退出码 0：全部截图通过亮度门禁
) else if "%RESULT%"=="4" (
    echo [FAIL] 探针退出码 4：有截图过暗 / 过曝 / 读回失败，详见 Probe_Summary.json
) else if "%RESULT%"=="3" (
    echo [FAIL] 探针退出码 3：没有找到 Tag=ProbeCamera 的探针机位（检查 bake_vs_dockyard.py）
) else (
    echo [完成] 探针退出码 %RESULT%
)
if exist "%SHOT_DIR%" (
    dir /B "%SHOT_DIR%\*.png"
) else (
    echo [WARN] 未生成截图目录：%SHOT_DIR%
)

if /I "%~1"=="-pause" pause
exit /b %RESULT%
