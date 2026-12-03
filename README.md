# TheChiBaCity 开发指南文档体系

> **文档状态**：`M0 ✅ 已交付 / M1 ✅ 已交付 / M2 🟡 部分完成（2026-12-03 设备B实测）`——单人可玩、SUDS 对话检定闭环、6 机位视觉探针、几何巡检、8 套回归与 `CompileAllBlueprints` 均已通过；
> M2 剩余：GE `ExecCalc` 资产替换过渡直伤、独立 `-game` 5 分钟双路线实机手玩复核。
> **联机（ListenServer + Client PIE 冒烟）按当前优先级暂缓**，服务端权威代码路径已就位。
> **目标引擎**：Unreal Engine 5.6.1（`++UE5+Release-5.6` / CL `44394996`，两端共用版本基线）；设备A为 `D:\UnrealEngine\UE_5.6`，设备B（当前设备）为 `F:\UnrealEngine\UE_5.6`，详见 [§五 双设备环境与隔离规约](#五双设备环境与隔离规约2026-12-02)。
> **核心技术栈**：`UE 5.6 C++` + `GAS (GameplayAbilities)` + `SUDS`（分支对话底座）+ `EnhancedInput` + `NavMesh`（探索）+ `自研 150cm 多层网格`（战斗）+ `Listen Server 联机支持`
> **更新日期**：2026-12-03

---

## 一、文档体系总览（唯一信源索引）

本体系已将前期复盘经验、开工避坑清单与项目开发规划整合为 **6 份现行核心规范 + 1 份只读历史归档**。下级 Agent 与人类开发者一律以 `docs/01` ~ `docs/06` 为准，**严禁将 `Z_参考归档` 中的 CausalWorld 业务架构直接套用于本项目**。

| 编号 | 文档路径 | 定位与职责 | 核心读者 |
|---|---|---|---|
| **00** | [README.md](README.md) | 总览入口、信源裁决优先级、角色阅读路径 | 全员 |
| **01** | [docs/01_总体架构与技术决策.md](docs/01_总体架构与技术决策.md) | 引擎与 `UE-SUDS` 版本核验、核心架构决策（ADR-01~06）、11 模块 DAG 划分、端到端数据流 | 架构师、全员 |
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
| 工程根 | `E:\E-Download\TheChiBaCity`（**2026-12-02 已落地**：`.uproject` + `Source/`（11 模块）+ `Config/` + `Plugins/SUDS` + `Scripts/` + `Content/`，已 `git init` 并提交） | 与A端通过版本控制同步，禁止直接复制A端本机配置 |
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

### 5.5 当前阶段状态（2026-12-02 更新）

* **M0 已交付**：`Scripts/build.bat` 全量编译 `Result: Succeeded`（退出码 0）；`-game -nullrhi -unattended -nosplash` 启动退出码 0；`SUDSTest` 46/46 PASS。
* **M1 已交付**：11 个模块（9 Runtime：L0–L3 共 8 + 主壳 `TheChiBaCity`；另 `TCAutomation` + `TheChiBaCityEditor`）编译通过；`TCCore` 契约、L1 三模块（World/RPG/Grid）与 L2/L3 骨架可运行；吸格/存档/规则数学/关卡烘焙 4 套回归 PASS。
* **M2 单人闭环主干已打通**：
  * **关卡**：`L_VS_DockyardGate.umap` 由 `bake_vs_dockyard.py` 幂等产出（34 Actor / 运行时烘焙 225 战斗格 / 4 出生点 / 6 探针机位 / 6 层 Outliner；修正台阶接至高台西沿、补给箱/油桶内移、静态小队角色接管不重刷占位缸）。
  * **数据与对话**：`DT_Skills`(18) / `DT_Backgrounds`(6) 由 CSV 生成；`import_dialogue.py` 已导入 `D_VS_GateGuard.sud`（含 `D_VS_GateGuardStrings`）并生成 `DT_Checks_VS`；`NPC_DockGuard_01` 挂载 `Talk` / `Pickpocket` / 尸体 `Loot` 动词，支持被动内心旁白、`Help`/`Guidance` 辅助、白检定锁态/线索解锁与红检定触发遭遇。
  * **战斗与 AI**：角色 `BeginPlay` 自动授予 `UTCGameplayAbility_Attack`（1d20 命中 vs 掩体 AC + 高地 +2 + 暴击双倍骰）；伤害触发专注 CON 豁免打断；`UTCCombatAIComponent` 支持近战/远程追击与攻击；借机攻击反应窗口已接通；伤害仍走 `UTCAttributeSet::ApplyDirectDamage` 过渡路径（`ExecCalc` 资产待 M3）。**进战吸格已精确落格心**（防穿墙扫掠忽略自身胶囊、改用未缩放胶囊半高、SmoothStep 归位 + 精确落位），沿格移动改为"每段走到点 + 平滑转向 + 终点吸附"，战斗操作有浮动提示（未命中/超出触及/移动力不足/非我方回合）。
  * **单人可玩与 HUD**：`Run_Playable_Demo.bat` 独立窗口启动；HUD 按 CausalWorld 视觉语言重写（黑曜石面板 + 暖金描边 + 投影、42px 标题横幅 + 方形徽章、卡片列表 + 左强调条、检定 pill、顶部浮动提示），对话改为贴底 960×344 电影化控制台（标题横幅 / 4px 强调条台词框 / 掷骰横幅 / 选项卡片 / 协助按钮）；`Party_Cleric` 自动扇形跟随；角色接入 `SKM_Manny_Simple` / `SKM_Quinn_Simple` + `ABP_Unarmed`。
  * **潜行姿态**：参考 CausalWorld 方案——`bCanCrouch` + 胶囊蹲伏 + 切 `ABP_Crouch` + `MM_Standing_To_Crouch` / `MM_Crouch_To_Stand` 过渡蒙太奇（过渡期锁速），资产位于 `Content/Combat/Animations/Crouch/`。
  * **验收**：8 套无头回归全 PASS（`Status=PASS`，0 失败）；`SUDSTest` 46/46 PASS；`CompileAllBlueprints` 0 错误 0 警告；几何巡检 15 项 0 问题；6 机位 SceneCapture 探针出图并完成人工审图（亮度 159.8~190.8）；HUD/对话/战斗/潜行四张实机截图核验通过。
* **M2 待办**：`ExecCalc` GE 资产替换过渡直伤、独立 `-game` 5 分钟双路线实机手玩验真。
* **联机**：`ListenServer + 1 Client` PIE 冒烟**暂缓**（当前优先级为单人可玩）；RPC 归属校验、`FTCDialogueClientView` 下发、GAS `Mixed/Minimal` 分级代码已就位。
* **版本控制**：已 `git init` 并持续提交；`.gitignore` 按 UE 标准覆盖产物/本机配置/生成资产，`.gitattributes` 对二进制启用 Git LFS，详见 [§5.6](#56-版本控制与-git-lfs-规约2026-12-03)。

### 5.6 版本控制与 Git LFS 规约（2026-12-03）

| 项 | 约定 |
|---|---|
| 主干 | 单主干 `master`；每个**可验证状态**一次提交，前缀 `feat:` / `fix:` / `docs:` / `chore:` / `assets:` |
| 忽略 | `.gitignore` 按 UE 标准：`Binaries/` `Build/` `DerivedDataCache/` `Intermediate/` `Saved/` `.vs/` `.vscode/` `.idea/` `*.sln` `*.suo` 等；另排除本机配置（`BuildConfiguration.xml`）、生成资产（`Content/Data/*.uasset`）、本地证据（`Regression_Summary.json` / `Probe_*.png` / `*.log`） |
| LFS | `.gitattributes` 对 `*.uasset` `*.umap` `*.upk` `*.udk` 及贴图/音频/模型/视频启用 `filter=lfs diff=lfs merge=lfs -text`；文本（`*.cpp/*.h/*.cs/*.ini/*.md/*.py/*.sud`）强制 `eol=lf`，`*.bat/*.cmd/*.ps1` 强制 `eol=crlf`。**已迁移 415 个资产**，主对象库 `667MB → 3.3MB`（LFS 存实体 746MB） |
| 必须入库 | 关卡依赖资产（`Content/Characters/Mannequins`、`Content/StarterContent`、`Content/Combat/Animations/Crouch`、`Content/Maps/*.umap`）；否则仅凭代码检出无法复现关卡 |
| 禁止入库 | 引擎与插件二进制、`Intermediate/`、`Saved/`、`*.log`、`BuildConfiguration.xml`、`UE_ENGINE_ROOT`/`UE_SDKS_ROOT` 等本机环境变量 |
| 新克隆 | 必须 `git lfs install && git lfs pull`（或 `git lfs checkout`）把指针还原为实体；漏做会得到 131 字节的指针文件，关卡加载即报错 |
| 复核命令 | `git lfs ls-files | wc -l` = **415**；`git status` 干净；`git lfs migrate info` 无"未追踪的大文件"；工作区资产为真实体积（如 `.umap` 244KB）而非 131 字节 |

---

## 六、已落地工程结构（2026-12-02，设备B）

```text
TheChiBaCity/
├── TheChiBaCity.uproject          # 11 模块 + GameplayAbilities/EnhancedInput/SUDS/Python
├── Source/
│   ├── TCCore/                    # L0：值类型 / 8 个跨模块接口 / GameplayTags / 确定性随机 / 服务注册表
│   ├── TCWorld/                   # L1：世界账本 / 任务 / 增量原子存档 / 场景装配
│   ├── TCRPG/                     # L1：AttributeSet / ASC / 5e 规则库 / 规则查询 / 角色注册
│   ├── TCGrid/                    # L1：150cm 多层网格 / 防穿墙吸格 / 高度 A* / LOS 掩体
│   ├── TCCombat/                  # L2：服务端回合机 / 沿格移动 / 遭遇 / 战术 AI
│   ├── TCDialogue/                # L2：SUDS 桥 / 白红检定 / 被动内心旁白 / 检查表
│   ├── TCInteraction/             # L2：玩家控制器(EnhancedInput+ServerRPC) / 角色 / 多动词交互 / 探索移动
│   ├── TCUI/                      # L3：本地模态栈 / STCHUDOverlayWidget（CausalWorld 风格）/ 浮动提示
│   ├── TCAutomation/              # L3：无头回归 Runner + 8 套件 + 视觉探针 + TC.RunRegression
│   ├── TheChiBaCity/              # 主壳：GameInstance(InitGlobalData) / AssetManager / GameMode
│   └── TheChiBaCityEditor/        # Editor：TC.EditorAudit（EntityId 唯一性巡检）
├── Config/                        # DefaultEngine/Game/Input/GameplayTags（含 TC_CombatLOS 通道）
├── Plugins/SUDS/                  # 外部源固定 commit 8b36640
├── .gitignore                     # UE 标准忽略（产物/本机配置/生成资产）
├── .gitattributes                 # LFS 追踪 uasset/umap 等二进制 + 文本 eol 规范
├── Run_Playable_Demo.bat          # 【入口】单人可玩切片（独立窗口，不打开编辑器）
├── Run_Visual_Probes.bat          # 【入口】6 机位视觉探针截图
├── Run_Regression.bat             # 【入口】无头回归 + 摘要
├── Scripts/
│   ├── build.bat / run_headless.bat / run_tests.bat / bake_level.bat   # CRLF + 纯 ASCII 输出
│   └── Levels/
│       ├── bake_vs_dockyard.py    # 幂等关卡烘焙（6 层 Outliner / Z 贴合 / 确定性 EntityId / 对话接线）
│       ├── import_data_tables.py  # CSV -> DT_Skills(18) / DT_Backgrounds(6)
│       ├── import_dialogue.py     # .sud -> USUDSScript + StringTable + DT_Checks_VS
│       ├── audit_level.py         # Actor 分类 + EntityId 缺失
│       ├── audit_lights.py        # 光源 Mobility/强度/天光/后处理巡检
│       ├── audit_meshes.py        # 静态网格资产赋值巡检
│       ├── audit_party.py         # 小队/守卫 EntityId 与 AssignedPlayerIndex 巡检（只读）
│       ├── audit_scene.py         # 几何巡检：落地贴合 / 掩体分级 / 取景 / 穿插
│       └── capture_probes.py      # 编辑器视口截图（-game 截图不可用时的备选通道）
└── Content/
    ├── Maps/L_VS_DockyardGate.umap            # 垂直切片关卡（34 Actor / 4 出生点 / 6 探针机位）
    ├── Data/DT_Skills.csv, DT_Backgrounds.csv # 唯一权威源（.uasset 由脚本生成，不入库）
    ├── Dialogue/D_VS_GateGuard.sud            # 被动旁白 + 白/红检定剧本（唯一权威源）
    ├── Dialogue/*.uasset                      # 导入产物（.sud 为源，重导入可重建，已入库便于直接试玩）
    ├── Characters/Mannequins/                 # Manny/Quinn 骨骼网格 + Unarmed 动画（关卡依赖，入库）
    ├── Combat/Animations/Crouch/              # 潜行姿态：ABP_Crouch + 蹲伏待机/移动/起落过渡
    └── StarterContent/                        # 码头石板/砖墙/海面/建筑与照明素材（关卡依赖，入库）
```

### 6.0 单人试玩与视觉验证入口

| 脚本 | 用途 | 说明 |
|---|---|---|
| `Run_Playable_Demo.bat` | 单人可玩切片 | 编辑器未运行时会先增量编译，再以 `-game -windowed` 启动，**不打开编辑器** |
| `Run_Visual_Probes.bat` | 6 机位截图 | 遍历 `Probe_*` 机位输出 `Saved/Screenshots/L_VS_DockyardGate/` |
| `Run_Regression.bat` | 逻辑回归 | `-TCRunRegression`，输出 `Regression_Summary.json` |

> **截图通道说明**：引擎自带的视口截图（`FScreenshotRequest` / `take_high_res_screenshot`）在无交互桌面会返回全黑或纯绿帧。
> 探针已改为 **SceneCapture2D → RenderTarget → PNG**（`-TCSceneCapture`），并输出每张图平均亮度用于自动校验
> （固定曝光正常 150~200（StarterContent 石板地面反照率偏高，均值本就偏上）、世界曝光 59~90（含大片黑天空）、全黑约 1、过曝 >240）。
> 若 SceneCapture 仍异常，再退回编辑器视口通道 `Scripts/Levels/capture_probes.py`。
>
> **光照基线（白盒，以 `bake_vs_dockyard.py` 为准）**：方向光 `pitch=-50 / yaw=35`、强度 **4.5 lux**（Movable，配合自动曝光）；
> `SkyLight` 实时捕获（强度 `0.65`）、`SkyAtmosphere` + 海港雾；无界后处理体积 `AutoExposureBias=-1.6`；暖色灯盏 `PointLight(12)`。
> 探针若加 `-TCWorldExposure` 则走世界自动曝光（等价于玩家所见），否则用固定手动曝光出图。

> **联调/截图入口（仅带参生效，不影响正常启动）**：
> `-TCHudShot` 加载 4s 后抓一张**含 Slate UI** 的整屏图到 `Saved/Screenshots/WindowsEditor/HUDCheck.png`；
> `-TCDemoDialogue` 自动与 `NPC_DockGuard_01` 开对话并推进两句（露出三个选项卡片）；
> `-TCDemoCombat` 自动触发 `Enc_VS_DockGate`；`-TCDemoCrouch` 自动进入潜行姿态。
> 组合示例：`UnrealEditor.exe <uproject> -game -windowed -ResX=1600 -ResY=900 -TCHudShot -TCDemoCombat`。

### 6.1 已通过的门禁证据

| 门禁 | 命令 | 结果 |
|---|---|---|
| 全量编译 | `Scripts\build.bat` | `Result: Succeeded`，退出码 0 |
| 无头启动 | `Scripts\run_headless.bat` | 退出码 0，`Game class is 'TCGameMode'`，IMC 运行时装配成功 |
| 无头回归 | `-game -nullrhi ... -TCRunRegression` | `Regression_Summary.json` → `Status=PASS`，**8/8** 套件通过（含对话锁态/防 S/L 回退/高地 LOS 借机专注/玩家 Pawn 身份与潜行） |
| SUDS 插件用例 | `-ExecCmds="Automation RunTests SUDSTest; Quit"` | 退出码 0 |
| 模块自检 | 日志 | 9 个子系统全部 `初始化完成`，`InitGlobalData 完成（GAS 就绪）` |
| 关卡烘焙 | `Scripts\bake_level.bat bake_vs_dockyard.py` | 幂等重跑成功，产出 `L_VS_DockyardGate.umap`（StarterContent 石板地面/砖墙/海面/码头建筑与照明 + Manny/Quinn 角色） |
| 关卡验收 | `-TCRunRegression`（切片关卡） | `VS_LevelBakeAndGridCoverage` PASS：网格 225 格 / 实体 8 个 0 重复 / 出生点 4 / 探针机位 6 |
| 数据与对话 | `import_data_tables.py` / `import_dialogue.py` | `DT_Skills`(18) / `DT_Backgrounds`(6)；`D_VS_GateGuard` + `D_VS_GateGuardStrings` + `DT_Checks_VS`(2) |
| 蓝图编译 | `-run=CompileAllBlueprints -nullrhi` | `0 errors, 0 warnings, 0 failed to load`（含 `ABP_Unarmed` 与 Mannequins/StarterContent） |
| 几何巡检 | `Scripts/Levels/audit_scene.py` | 检查项 15 / 问题 0：落地贴合、掩体分级、取景、穿插、光源朝向全部 PASS |
| 单人可玩 | `Run_Playable_Demo.bat` | 独立窗口 1600×900 + CausalWorld 风格 0-Tick Slate HUD（先攻条 / 小队卡 / 任务卡 / 动作栏 / 战况日志 / 贴底对话控制台 / 浮动提示）；独立 `ATCCameraRigActor`（`WASD` 平移镜头、滚轮缩放、中键/`Q`/`R` 旋转、`F` 回中）；左键地面 NavMesh 寻路（战中 150cm 格移动）、左/右键守卫开战、`C` 潜行（`ABP_Crouch`）、多动词交互弹窗、`Tab`/左侧头像切人、`Space` 推进对话/结束回合 |
| HUD / 对话控制台 | `-TCHudShot -TCDemoDialogue` | 贴底 960×344 电影化控制台：标题横幅（徽章 + 说话人 + 副标题）/ 4px 强调条台词框 / 掷骰横幅 / 三张选项卡（技能 · DC · 成功率 · 红检定标记）/ 协助与继续按钮；截图核验通过 |
| 战斗 HUD | `-TCHudShot -TCDemoCombat` | 先攻序列条（第 N 轮 + 4 名参战者卡）+ 顶部浮动提示「遭遇战开始：4 名参战者，第 1 轮」+ 移动力/行动点/结束回合 + 敌方格框；截图核验通过 |
| 潜行姿态 | `-TCHudShot -TCDemoCrouch` | `ABP_Crouch` 生效，角色明显压低屈膝；过渡期锁速；截图核验通过 |
| 视觉探针 | `Run_Visual_Probes.bat` | 6 张图落盘 `Saved/Screenshots/L_VS_DockyardGate/`，人工多模态审图通过（Manny/Quinn 阵营分色、石板铺装、海面与海港雾效正常，无浮空/过曝/切边） |
| 渲染基线 | 关卡内光源/后处理 | 方向光 `4.5`（`pitch=-50`，Movable）、`SkyAtmosphere` + `SkyLight(0.65)`、`ExponentialHeightFog`、暖色灯盏 `PointLight(12)`、PP `AutoExposureBias=-1.6` |

### 6.2 已知限制（当前版本）

1. **骨骼动画待丰富**：已接入 UE5 内置 `SKM_Manny_Simple` / `SKM_Quinn_Simple` + `ABP_Unarmed`（攻击/受击/死亡）与 `ABP_Crouch`（潜行待机/潜行/横移/起落过渡）；暂缺武器/法术手部装备模型与专属施法动画。
2. **伤害走过渡路径**：`ApplyDirectDamage` 直接改 `UTCAttributeSet`，`UGameplayEffectExecutionCalculation` 资产与 `GameplayCue` 在 M3 补齐。
3. **联机未验证**：代码路径已按 Listen Server 权威实现（单人 `NM_Standalone` 允许 P0 代控小队队友回合），未做 2 人 PIE 冒烟。
4. **批处理脚本必须纯 ASCII**：`cmd` 按 OEM 码页解析 `.bat`，UTF-8/GBK 中文会被拆断并误判为重定向，曾在工程根生成 0 字节垃圾文件；`Scripts/*.bat` 已统一为英文输出，中文说明保留在 `docs/` 与 `rem` 之外的文档里。

---

## 七、文档同步记录

| 日期 | 变更 | 影响文档 |
|---|---|---|
| 2026-12-02 | 首次建立 6 份规范 + 归档索引；M0 环境与 SUDS 版本锚点 | 全部 |
| 2026-12-02 | M1 骨架落地：11 模块编译通过、契约冻结、吸格/存档回归 PASS | 01/02/05/06 |
| 2026-12-02 | M2 底座打通：关卡烘焙、DataTable、GAS 攻击、对话观战复制、单人可玩、SceneCapture 探针、几何巡检；**黑屏（方向光朝向）与过曝（10 lux + PP 曝光）两个阻断问题闭环** | 全部 |
| 2026-12-02 | 本次一致性校准：删除"规划态/待制作"旧表述、模块数统一为 11、修正容器/门 pivot 规则、移除不存在的 `BuildPaths` 口径、把 `GridLink`/`CameraFade` 标注为 M5 规划项、补"已知限制" | 全部 |
| 2026-12-03 | 玩家体验与表现打磨：修复单人 P1 牧师回合卡死、网格 `IgnoredEntities` 反转与移动占格/AI 近距逼近、多动词交互弹窗、油桶 `2d6` 火焰引爆、`WASD` 打断寻路、相机缩放/旋转、HUD 战报/血条/背包、接入 Manny/Quinn + `ABP_Unarmed` 与 StarterContent 码头港场景；全部 7 套回归、SUDS、蓝图编译与 6 机位审图 PASS | README |
| 2026-12-03 | 操作、镜头与 UI 深度重构：引入独立 CRPG 摄像机 `ATCCameraRigActor`（镜头与角色朝向完全解耦，`WASD` 平移、中键/`Q`/`R` 旋转、滚轮缩放、`F` 回中）；升级 NavMesh 投影点地寻路与目的地路径指示；增加守卫 `[攻击（进入战斗）]` 动词、右键开战、热键栏 `[攻击/开战]` 及战中超距自动接近攻击；按 BG3/DOS2 重排左侧竖排小队头像、顶部战时先攻队列、右上任务目标指引、底部快捷动作栏（含背包抽屉）与右下可折叠日志；编译、`7/7` 回归、SUDS、全工程蓝图编译及实机启动冒烟通过 | README |
| 2026-12-03 | **修复实机阻断 P0**：关卡静态小队角色被引擎 `AutoPossessAI` 自动附身 `AIController`，导致 `ATCGameMode` 的"无控制器才接管"条件永不成立，玩家拿到 `EntityId` 为空的占位 Pawn，攻击/对话/遭遇全部失效（日志 11 次"找不到遭遇发起者 None"）。修复：`ATCPartyCharacter` 关闭 `AutoPossessAI`、补 `SpawnDefaultPawnAtTransform` 接管路径、空身份兜底回填 `Party_P<index>`；同时开启 `NavAgentProperties.bCanCrouch` 恢复 C 潜行。新增 `VS_PlayerPawnIdentityAndStealth` 套件（身份/注册表/操控归属/潜行/端到端进战）堵住回归盲区，**8/8 PASS** | README/01/03/04/05/06 |
| 2026-12-03 | **修复对话接线断链 P1**：`D_VS_GateGuard` 资产已导入且单元回归 PASS，但 `bake_vs_dockyard.py` 未给 `NPC_DockGuard_01` 写 `DialogueScriptPath`，`Talk` 动词因空路径被 `GetAffordanceOptions` 过滤，实机永远点不出"交谈"。修复：烘焙脚本写入脚本路径并重烘焙（Actor 数/实体/格数不变，.umap 仅增 163B），`VS_LevelBakeAndGridCoverage` 增加"至少 1 个 NPC 具备可加载脚本 + Talk 动词"断言。同时校准 SceneCapture 固定曝光 `11.3 -> 10.8`、统一亮度判据为 `150~200`，并校正文档中方向光 `10 -> 4.5 lux`、PP `-1.3 -> -1.6` 的旧值 | README/04/05/06 |
| 2026-12-03 | **UI 重构 + 蹲伏动画 + 战斗修复**：① HUD 按 CausalWorld 视觉语言重写（黑曜石/暖金/投影、标题横幅+徽章、卡片+强调条、检定 pill、浮动提示），对话改为贴底 960×344 电影化控制台；② 蹲伏接入 `ABP_Crouch` + 起身/下蹲过渡蒙太奇（资产自 CausalWorld 移植到 `Content/Combat/Animations/Crouch/`）；③ **吸格不落格心根因**：防穿墙扫掠未忽略自身胶囊 → 100% 退化为"足下临时格"，修复后 `fallback=0` 且回归新增"脚底距格心 ≤5cm"断言；④ 沿格移动重写（精确到点 + 平滑转向 + 终点吸附），攻击/移动被拒时给出中文浮动提示；⑤ 批处理脚本转纯 ASCII（cmd 按 OEM 码页解析中文会断行并误重定向） | README/03/05 |

| 2026-12-03 | **全量一致性校准 + 仓库整理**：同步 HUD 重构 / 蹲伏姿态 / 战斗反馈 / 吸格修复的当前实现；`TCCore` 接口数 7→8（新增 `ITCCombatFeedbackSink`）并在 `02` 补齐契约；`03` 补「流程 C 操作拒绝与反馈」与吸格扫掠红线；`04/05/06` 同步资产入库与门禁项；README 新增 §5.6 版本控制与 Git LFS 规约、§6.0 联调截图入口、§6.1 三条视觉证据行；`.gitignore` 按 UE 标准重写、`.gitattributes` 启用 Git LFS | 全部 |

### 7.1 文档一致性自检（每次改动后执行）

1. 状态词只剩三种：`✅ 已交付` / `🟡 部分完成` / `⏳ 规划项`；禁止再出现"规划态（待实现）"这类全局措辞。
2. 模块数量、回归套件数、Actor 数、亮度区间等**数字只在 README §5.5 / §6.1 定义一次**，其余文档引用不重复写死。
3. 文档提到的类/命令必须能在 `Source/` 或 `Scripts/` 里 grep 到；查不到的一律标 `⏳ 规划项`。
4. 每次验收跑完，先更新 `README §6.1` 证据表，再改 `docs/06` 勾选项，最后改 `docs/05` Gate 清单，避免三处口径打架。
