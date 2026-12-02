# TheChiBaCity 开发指南文档体系

> **文档状态**：`M0 已交付 + M1 骨架落地 + M2 切片底座打通（2026-12-02，设备B实测）`；M2 剩余：联机冒烟与视觉探针
> **目标引擎**：Unreal Engine 5.6.1（`++UE5+Release-5.6` / CL `44394996`，两端共用版本基线）；设备A为 `D:\UnrealEngine\UE_5.6`，设备B（当前设备）为 `F:\UnrealEngine\UE_5.6`，详见 [§五 双设备环境与隔离规约](#五双设备环境与隔离规约2026-12-02)。
> **核心技术栈**：`UE 5.6 C++` + `GAS (GameplayAbilities)` + `SUDS`（分支对话底座）+ `EnhancedInput` + `NavMesh`（探索）+ `自研 150cm 多层网格`（战斗）+ `Listen Server 联机支持`
> **更新日期**：2026-12-02

---

## 一、文档体系总览（唯一信源索引）

本体系已将前期复盘经验、开工避坑清单与项目开发规划整合为 **6 份现行核心规范 + 1 份只读历史归档**。下级 Agent 与人类开发者一律以 `docs/01` ~ `docs/06` 为准，**严禁将 `Z_参考归档` 中的 CausalWorld 业务架构直接套用于本项目**。

| 编号 | 文档路径 | 定位与职责 | 核心读者 |
|---|---|---|---|
| **00** | [README.md](README.md) | 总览入口、信源裁决优先级、角色阅读路径 | 全员 |
| **01** | [docs/01_总体架构与技术决策.md](docs/01_总体架构与技术决策.md) | 引擎与 `UE-SUDS` 版本核验、核心架构决策（ADR-01~05）、9 模块 DAG 划分、端到端数据流 | 架构师、全员 |
| **02** | [docs/02_模块接口与数据契约.md](docs/02_模块接口与数据契约.md) | `TCCore` 冻结结构体/服务接口、RPC 边界、GAS 属性与状态契约、DataAsset/Tag/SUDS/存档 Schema | 并行模块开发 Agent |
| **03** | [docs/03_核心子系统与联机设计.md](docs/03_核心子系统与联机设计.md) | D&D 5e+GAS 回合驱动设计、DE 叙事精髓×跑团自由度、`NavMesh↔Grid` 切换状态机、多人联机复制与增量存档 | RPG/对话/网格/战斗/联机 Agent |
| **04** | [docs/04_场景设计与Agent关卡开发指南.md](docs/04_场景设计与Agent关卡开发指南.md) | 网格对齐空间规范、高低差/掩体/屋顶遮挡、多人出生点、Agent Editor Python 烘焙流水线与一致性巡检 | 关卡 Agent、策划、QA |
| **05** | [docs/05_工程规范与避坑检查清单.md](docs/05_工程规范与避坑检查清单.md) | 本地环境 Gate 0–4 检查单、C++/输入/UI/动画/脚本/双闭环测试规范、症状速查与代码评审红线 | 全员、Code Reviewer |
| **06** | [docs/06_里程碑Roadmap与Agent分发规约.md](docs/06_里程碑Roadmap与Agent分发规约.md) | M0→M5 里程碑路线（先垂直切片后横向铺系统）、可验证验收标准、下级 Agent 任务分发包模板 | 指挥者、QA |
| **Z** | [docs/Z_参考归档/CausalWorld复盘_UE工程开发与本地环境经验.md](docs/Z_参考归档/CausalWorld复盘_UE工程开发与本地环境经验.md) | 历史参考归档：仅用于查证本机环境踩坑根因；其中 CausalWorld 专属业务方案（如单写者反 GAS、7-Slot、纯徒手等）**不适用本项目** | 仅故障溯源查阅 |

---

## 二、唯一信源与裁决优先级

1. **真实代码层**：已合入的 `Source/`、`Config/`、`Content/`、`Plugins/`
2. **现行规范层**：`docs/01` ~ `docs/06`（任何参数、接口或 Tag 只在一处权威定义，其余文档仅做链接引用）
3. **只读归档层**：`docs/Z_参考归档/`（不得直接作为本项目编码依据）

---

## 三、按角色快速阅读路径

* **指挥者 / 架构统筹**：`README.md` → `01_总体架构与技术决策` → `06_里程碑Roadmap与Agent分发规约`
* **L0/L1/L2 核心模块并行 Agent**：`01`（第 3 章 DAG）→ `02_模块接口与数据契约`（先对齐冻结接口）→ `03_核心子系统与联机设计`（对应子系统节）→ `05_工程规范`
* **关卡 / 场景构建 Agent**：`04_场景设计与Agent关卡开发指南` → `05_工程规范`（Python 无 `-nullrhi` 规则与 Z 贴合）→ `06`（对应里程碑切片规格）
* **测试 / 验收 Agent**：`06_里程碑Roadmap`（验收清单）→ `05_工程规范`（无头命令行 + 固定机位视觉探针）

---

## 四、前置核验现状速览（设备A记录，2026-12-02）

> 本节记录的是**设备A**的核验结果，原文档中的“本机”均指设备A；**设备B的实测结论见 §五**，不得把本节路径直接套用到当前设备。

* **UE 5.6.1 锁定**：设备A存在 `D:\UnrealEngine\UE_5.6`（5.6.1，CL `44394996`）与 VS2022（`D:\Program Files\Microsoft Visual Studio\2022`）。待补：`UE_ENGINE_ROOT` 用户环境变量及 `BuildConfiguration.xml` 并发参数调优。
* **`UE-SUDS` 匹配度**：设备A的 `E:\llmUsage\UnrealEngine\UE-SUDS` 源码已含 UE 5.4/5.5/**5.6**/5.8 兼容宏，**无需升级或切换外部版本分支**；但该目录被拆成 `SUDS-master/`（`.uplugin`+`Content`）与上层 `Source/`，仅作合并方式的历史参考。**SUDS 改由外部源（如 GitHub）按固定版本/Commit 获取**，两端各自组装到 `Plugins/SUDS/` 并用 `SUDSTest` 验通；设备B本机无现成源码目录。
* **联机与 GAS 路线修正**：鉴于本项目后续将尝试 **Co-op 多人联机**，且不沿用 CausalWorld 专属的 `WorldSimulation` 单体业务范式，现明确 **采用 `GAS (GameplayAbilities)`** 承载属性/技能/状态与跨端复制，并采用 **服务端权威（Listen Server）** 架构。

---

## 五、双设备环境与隔离规约（2026-12-02）

> 本项目为 **设备A（既有开发机，本套文档初稿来源）** 与 **设备B（当前工作机）** 协同开发。`docs/01`~`06` 中历史表述的“本机”一律指设备A。环境信息按端维护：**共享的是引擎版本、插件版本与工程规则，不共享本机路径、环境变量与本地工具链配置**。

### 5.1 共享基线 vs 设备私有

| 类别 | 两端共享（必须一致，进版本控制） | 设备私有（各端自维护，禁止跨端假设） |
|---|---|---|
| 引擎 | UE **5.6.1**，`++UE5+Release-5.6`，CL **44394996** | 安装根目录、可执行文件绝对路径 |
| 插件 | 外部源（GitHub 等）上**固定的 SUDS URL + Commit/Tag**（登记后两端一致）、统一启用插件清单 | 本地 `Plugins/SUDS` 工作副本、`AdditionalPluginDirectories`、`EngineWire`/MCP 等本机插件与凭据 |
| 工程 | 源码、`Config/`、`Content/`、`Scripts/`、本套 `docs/` | `UE_ENGINE_ROOT` / `UE_SDKS_ROOT`、`BuildConfiguration.xml`、`Intermediate/` 联接位置 |
| 规则 | `[01]~[06]` 架构、契约、工程门禁与验收标准 | 编译器注册方式（A 端 VS2022 / B 端 AutoSDK）、盘符与剩余空间 |

### 5.2 设备A（文档记录值，2026-12-01/02 实测，由A端复核）

| 项 | 记录值 |
|---|---|
| 引擎 | `D:\UnrealEngine\UE_5.6`（5.6.1，CL `44394996`）；另装 4.26 / 4.27 / 5.0 / 5.3 |
| 工程根 | 文档未明确（由A端补填；其历史同类工程位于 `E:\llmUsage\` 下，不可据此推断本项目路径） |
| 工具链 | VS2022 `D:\Program Files\Microsoft Visual Studio\2022`，`vswhere` 可查 |
| `UE_ENGINE_ROOT` | 用户/系统均未设置（A端待配置为 `D:\UnrealEngine\UE_5.6`） |
| `BuildConfiguration.xml` | 已有 `bAllowUBAExecutor=false`、`bUseUnityBuild=true`；仍为 `MaxParallelActions=2`、`MemoryPerActionBytes=3221225472`，待调优 |
| SUDS 源 | `E:\llmUsage\UnrealEngine\UE-SUDS`（`SUDS-master/` 与上层 `Source/` 拆散）；另有 `E:\llmUsage\Unreal_mcp` / `EngineWire`（历史归档记录） |
| 磁盘 | 记录值：`C:` 余 15.5GB、`D:` 112.3GB、`E:` 152.9GB |

### 5.3 设备B（当前设备实测，2026-12-02）

| 项 | 实测结论 | 处理动作 |
|---|---|---|
| 主机/系统 | `LAPTOP-OJV03A5F`；Windows 10 家庭中文版 19045 x64；12 逻辑核 / 15.6GB RAM | 两端编译均须 `-WaitMutex -NoHotReload`；并发 6 需结合 16GB 内存观察 |
| 工程根 | `E:\E-Download\TheChiBaCity`（**2026-12-02 已落地**：`.uproject` + `Source/`（11 模块）+ `Config/` + `Plugins/SUDS` + `Scripts/` + `Content/Dialogue`，尚未 `git init`） | 与A端通过版本控制同步，禁止直接复制A端本机配置 |
| 引擎 | `F:\UnrealEngine\UE_5.6`，`Build.version` = 5.6.1 / CL `44394996` / `++UE5+Release-5.6`；**`D:\UnrealEngine` 不存在** | A端 `D:` 路径在B端无效；脚本只读 `UE_ENGINE_ROOT`，环境变量未设时按 A→B 顺序探测回退 |
| `UE_ENGINE_ROOT` / `UE_SDKS_ROOT` | **已设置**：用户级 `UE_ENGINE_ROOT=F:\UnrealEngine\UE_5.6`；用户级 `UE_SDKS_ROOT=E:\UE_AutoSDK`（UBT 实测识别 `VS2022\14.44.35219` + WinSDK 10.0.26100.0） | 保留 AutoSDK 变量，**均不入仓库** |
| 工具链 | `vswhere.exe` 存在但查询返回空；`C:/D:/F:` 常见路径下无 VS2022。`E:\UE_AutoSDK\HostWin64\Win64\{VS2022\14.44.35207, DIA SDK\VS2022}` 存在，`cl.exe` 可找到 | B端依赖 AutoSDK 供 UBT 使用；不沿用A端“VS2022 已注册”结论，M0 以 `Build.bat` 全量 0 错误为准 |
| `BuildConfiguration.xml` | **已写入** `bAllowUBAExecutor=false`、`MaxParallelActions=6`、`MemoryPerActionBytes=0`（原空配置已备份为 `.bak_20261202`） | 实测 114 actions 并行 61s 完成，无 UBA 卡死 |
| 磁盘 | `C:` 余 20.7GB、`D:` 45.5GB、`E:` 34.9GB、`F:` 218.5GB；物理盘为两块 NVMe SSD（盘符映射未逐一验证） | 工程与 `Intermediate/` 只放 `E:`/`F:`；`C:` 空间紧张，禁止放构建产物；B端可优先考虑 `F:` 做联接 |
| SUDS 源 | **已组装** `Plugins/SUDS`（外部源 `https://github.com/sinbad/SUDS`，commit `8b36640df715cfb703746bb032140bad0766f2de`，2026-11-12）；`SUDS`/`SUDSEditor`/`SUDSTest` 三模块随工程编译通过 | 版本锚点登记于本节；A端按同一 URL + commit 取件，两端跑 `SUDSTest` 校验 |
| MCP / 外部插件 | `E:\llmUsage\Unreal_mcp` 不存在；无 `EngineWire`。旧 CausalWorld(B) 的 `.uproject` 仍保留A端 `AdditionalPluginDirectories` 与 `EngineWire` 声明（路径已失效，属历史坑） | 新工程 `.uproject` 禁止写死A端插件目录；确需保留声明时在 Target.cs 条件禁用；本机 MCP/插件配置不入库 |

### 5.4 隔离铁律

1. **禁止写死盘符**：共享脚本与文档只用 `<ProjectRoot>` / `<UE_ENGINE_ROOT>` 占位；`D:`/`F:` 仅出现在各端环境表中，探测顺序为 `UE_ENGINE_ROOT` → `D:\UnrealEngine\UE_5.6`(A) → `F:\UnrealEngine\UE_5.6`(B)。
2. **环境变量本地化**：`UE_ENGINE_ROOT`、`UE_SDKS_ROOT`、`BuildConfiguration.xml`、AutoSDK、MCP/EngineWire 配置一律各端本地维护并忽略提交。
3. **插件靠外部版本锚点同步**：SUDS 以外部仓库的**固定 URL + Commit/Tag** 为唯一版本源（选定后登记到本节）；两端各自获取并组装到 `Plugins/SUDS/`，用 `SUDSTest` 校验，不引用对方本机路径。
4. **表述规范**：后续文档写“设备A/设备B”；单独出现“本机”时指读者当前所在设备，环境结论必须附实测日期与设备名。
5. **变更留痕**：环境事实只更新本节与 `docs/01` §2；A/B 各自维护自己那一列，不替对方“推测”实测值。

### 5.5 当前阶段状态（2026-12-02 晚）

* **M0 已交付**：`Scripts/build.bat` 全量编译 `Result: Succeeded`（退出码 0）；`-game -nullrhi -unattended -nosplash` 启动退出码 0；`TC.RunRegression` 3 套件 `Status=PASS`；`SUDSTest` 已随工程编译。
* **M1 骨架已落地**：11 个模块（8 Runtime + TCAutomation + 主壳 + Editor）全部编译通过，契约层 `TCCore` 冻结类型/接口/标签已实现，L1 三模块（World/RPG/Grid）与 L2/L3 骨架可运行。
* **M2 待制作**：`.umap` 关卡、`.sud` 资产导入、GAS 能力/GE 资产、DataTable 资产、视觉探针截图。
* **共享仓库尚未建立**：源码已就绪，首次 `git init` 在本轮收尾执行；`.gitignore` 已覆盖构建产物与本机配置。
* 模块分工、A端半成品状态、A端环境变量的实际设置均不在本阶段处理。

---

## 六、已落地工程结构（2026-12-02，设备B）

```text
TheChiBaCity/
├── TheChiBaCity.uproject          # 11 模块 + GameplayAbilities/EnhancedInput/SUDS/Python
├── Source/
│   ├── TCCore/                    # L0：值类型 / 6 大服务接口 / GameplayTags / 确定性随机 / 服务注册表
│   ├── TCWorld/                   # L1：世界账本 / 任务 / 增量原子存档 / 场景装配
│   ├── TCRPG/                     # L1：AttributeSet / ASC / 5e 规则库 / 规则查询 / 角色注册
│   ├── TCGrid/                    # L1：150cm 多层网格 / 防穿墙吸格 / 高度 A* / LOS 掩体
│   ├── TCCombat/                  # L2：服务端回合机 / 沿格移动 / 遭遇 / 战术 AI
│   ├── TCDialogue/                # L2：SUDS 桥 / 白红检定 / 被动内心旁白 / 检查表
│   ├── TCInteraction/             # L2：玩家控制器(EnhancedInput+ServerRPC) / 角色 / 多动词交互 / 探索移动
│   ├── TCUI/                      # L3：本地模态栈 / 对话与战斗 HUD 视图模型（0-Tick）
│   ├── TCAutomation/              # L3：无头回归 Runner + 3 套件 + TC.RunRegression
│   ├── TheChiBaCity/              # 主壳：GameInstance(InitGlobalData) / AssetManager / GameMode
│   └── TheChiBaCityEditor/        # Editor：TC.EditorAudit（EntityId 唯一性巡检）
├── Config/                        # DefaultEngine/Game/Input/GameplayTags（含 TC_CombatLOS 通道）
├── Plugins/SUDS/                  # 外部源固定 commit 8b36640
├── Run_Playable_Demo.bat          # 【入口】单人可玩切片（独立窗口，不打开编辑器）
├── Run_Visual_Probes.bat          # 【入口】6 机位视觉探针截图
├── Run_Regression.bat             # 【入口】无头回归 + 摘要
├── Scripts/
│   ├── build.bat / run_headless.bat / run_tests.bat / bake_level.bat   # CRLF
│   └── Levels/
│       ├── bake_vs_dockyard.py    # 幂等关卡烘焙（6 层 Outliner / Z 贴合 / 确定性 EntityId）
│       ├── import_data_tables.py  # CSV -> DT_Skills(18) / DT_Backgrounds(6)
│       ├── audit_level.py         # Actor 分类 + EntityId 缺失
│       ├── audit_scene.py         # 几何巡检：落地贴合 / 掩体分级 / 取景 / 穿插
│       └── capture_probes.py      # 编辑器视口截图（-game 截图不可用时的备选通道）
└── Content/
    ├── Maps/L_VS_DockyardGate.umap   # 垂直切片白盒关卡（33 Actor / 4 出生点 / 6 探针机位）
    ├── Data/DT_Skills.csv, DT_Backgrounds.csv   # 唯一权威源（.uasset 由脚本生成，不入库）
    └── Dialogue/D_VS_GateGuard.sud              # 被动旁白 + 白/红检定剧本
```

### 6.0 单人试玩与视觉验证入口

| 脚本 | 用途 | 说明 |
|---|---|---|
| `Run_Playable_Demo.bat` | 单人可玩切片 | 编辑器未运行时会先增量编译，再以 `-game -windowed` 启动，**不打开编辑器** |
| `Run_Visual_Probes.bat` | 6 机位截图 | 遍历 `Probe_*` 机位输出 `Saved/Screenshots/L_VS_DockyardGate/` |
| `Run_Regression.bat` | 逻辑回归 | `-TCRunRegression`，输出 `Regression_Summary.json` |

> **截图通道说明**：引擎自带的视口截图（`FScreenshotRequest` / `take_high_res_screenshot`）在无交互桌面会返回全黑或纯绿帧。
> 探针已改为 **SceneCapture2D → RenderTarget → PNG**（`-TCSceneCapture`），并输出每张图平均亮度用于自动校验（正常 100~170，全黑约 1）。
> 若 SceneCapture 仍异常，再退回编辑器视口通道 `Scripts/Levels/capture_probes.py`。
>
> **光照基线（白盒）**：方向光 `pitch=-50 / yaw=35`、强度 **10 lux**（UE 默认，配合自动曝光）；
> 无界后处理体积 `AutoExposureBias=-1.3`；地面用 `WorldGridMaterial` 灰色网格便于判读。
> 探针若加 `-TCWorldExposure` 则走世界自动曝光（等价于玩家所见），否则用固定手动曝光出图。

### 6.1 已通过的门禁证据

| 门禁 | 命令 | 结果 |
|---|---|---|
| 全量编译 | `Scripts\build.bat` | `Result: Succeeded`，退出码 0（114 actions / 61s） |
| 无头启动 | `Scripts\run_headless.bat` | 退出码 0，`Game class is 'TCGameMode'`，IMC 运行时装配成功 |
| 无头回归 | `-game -nullrhi ... -TCRunRegression` | `Regression_Summary.json` → `Status=PASS`，3/3 套件通过 |
| 模块自检 | 日志 | 9 个子系统全部 `初始化完成`，`InitGlobalData 完成（GAS 就绪）` |
| 关卡烘焙 | `Scripts\bake_level.bat bake_vs_dockyard.py` | 幂等重跑成功（清空 33 Actor 后重建），产出 `L_VS_DockyardGate.umap` |
| 关卡验收 | `-TCRunRegression`（切片关卡） | `VS_LevelBakeAndGridCoverage` PASS：网格 225 格 / 实体 8 个 0 重复 / 出生点 4 / 探针机位 6 |
| 数据资产 | `import_data_tables.py` | `DT_Skills` 18 行、`DT_Backgrounds` 6 行 |
| 几何巡检 | `Scripts/Levels/audit_scene.py` | 检查项 14 / 问题 0：落地贴合、掩体分级、取景、穿插全部 PASS |
| 单人可玩 | `Run_Playable_Demo.bat` | 独立窗口 1600×900 启动；WASD/点地移动、E 交互、C 潜行、F 触发遭遇/攻击、空格结束回合 |
