@echo off
chcp 65001 >nul
setlocal
echo ================================================================
echo   TheChiBaCity 单人可玩切片 (Playable Demo)
echo   独立窗口化启动（1600x900），不打开编辑器
echo ================================================================
echo 【探索 (NavMesh)】:
echo   [鼠标左键]      点地移动 / 点击可交互物执行首个可用动词
echo   [W/A/S/D]       直接移动（相机朝向为前）
echo   [E]             对光标下物体执行交互（检视 / 撬锁 / 破门 / 搜刮）
echo   [C]             潜行蹲伏切换
echo.
echo 【战斗 (150cm 立体网格)】:
echo   [F]             触发码头遭遇战（以当前角色为发起者）
echo   [鼠标左键]      战斗中点目标格移动（消耗移动预算）
echo   [F]             攻击最近的可及敌人（消耗行动点）
echo   [空格]          结束当前回合
echo.
echo 【提示】:
echo   1. 战斗进战会执行"防穿墙吸格"，角色平滑归位到格心
echo   2. 受击/死亡由服务端 GAS AttributeSet 结算，尸体转为可搜刮容器
echo   3. 退出请按 Alt+F4 或控制台输入 quit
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
set "BUILD_CMD=%UE_ENGINE_ROOT%\Engine\Build\BatchFiles\Build.bat"
set "PROJECT_PATH=%~dp0TheChiBaCity.uproject"

if not exist "%ENGINE_EXE%" (
    echo [ERROR] 找不到 %ENGINE_EXE%
    if /I "%~1"=="-pause" pause
    exit /b 1
)

tasklist /FI "IMAGENAME eq UnrealEditor.exe" 2>NUL | find /I "UnrealEditor.exe" >NUL
if "%ERRORLEVEL%"=="0" (
    echo [提示] 编辑器正在运行，跳过离线编译（改动 C++ 请在编辑器内 Ctrl+Alt+F11 热重载）
) else (
    echo [自动构建] 编辑器未运行，增量编译最新 C++ ...
    call "%BUILD_CMD%" TheChiBaCityEditor Win64 Development -project="%PROJECT_PATH%" -WaitMutex -NoHotReload -NoUBA
    if errorlevel 1 (
        echo [ERROR] 编译失败，请查看上方输出
        if /I "%~1"=="-pause" pause
        exit /b 1
    )
)

echo.
echo [启动] 正在启动单人切片 L_VS_DockyardGate ...
"%ENGINE_EXE%" "%PROJECT_PATH%" -game -windowed -ResX=1600 -ResY=900 -log
set "RESULT=%ERRORLEVEL%"

if not "%RESULT%"=="0" (
    echo.
    echo [提示] 游戏异常退出 (ExitCode: %RESULT%)
    if /I "%~1"=="-pause" pause
)
exit /b %RESULT%
