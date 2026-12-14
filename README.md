# TheChiBaCity 开发指南文档体系

> **文档状态**：`M0 ✅ / M1 ✅ / M2 🟡（仅差本机 5 分钟双路线手玩）/ M3 核心战斗、动作表数据化、状态规则表、表现层、模块化 UI 与 Mixamo 动画体系已落地`（对齐 2026-12-12）。单人可玩、SUDS 对话检定闭环、GAS `ExecCalc` 伤害/治疗与 **17 条动作定义（16 条玩家动作 + AI 处决，含毒瓶与控制法术）**、**`DT_StatusRules.csv` 19 状态 × 22 列规则表（禁行动/移动/反应、攻击优劣势、近战自动重击、豁免自动失败/劣势）**、**5e 优劣势（含近身远程劣势）与悬停优/劣势来源提示**、**小队共享经验 / Lv1–5 成长 / 短休·长休资源**、**战斗全灭失败结算（读档最近自动档 / 重开本关，探索态可恢复）**、**敌方 AI 战术升级（无法出手时回避自保、残血自饮药水、多敌聚团时投掷炸弹、集火残血目标、对两次死亡豁免失败的倒地队员受限补刀；消耗品经统一容器解析从各自容器扣减，不再误扣玩家共享背包）**、**小队倒地濒死 / 死亡豁免（HP 归零转昏迷、可被治疗救起；回合开始掷死亡豁免：自然 20 苏醒、3 成功稳定、3 失败阵亡；胜利后自动起身；HUD/铭牌显示「濒死」与豁免进度）**、**统一视觉与结构的全套 Slate UI（车卡 / 档案 / 背包 / 暂停存读档 / 日志 / 搜刮 / 单位观察 / 通关结算 / 战斗全灭 9 个全屏面板 + HUD + 贴底对话控制台 + 技能人格化内心声线 + 心智内阁）**、**5 角色 × 32 段 Mixamo 动画（160 个 AnimSequence）+ 统一移动状态机 + 动作表 `AnimationSlots` 驱动 + 低模武器代理**、14 套无头回归、`CompileAllBlueprints` 与 7 机位视觉探针均已通过。
> **同步基线（2026-12-12）**：编译 `Result: Succeeded`、回归 `14/14`、探针 `7/7`（均值 97.7~123.2，黄昏调色基线）、战斗 HUD / 探索 HUD / 对话控制台 / 战斗全灭结算卡 1600×900 实机截图核验（技能栏单字徽标 + 强调色、悬停预览分行、等级/经验、短休·长休入口、说话人徽标、心智内阁声线带、可滚动对话历史、模态/Toast 淡入与先攻呼吸描边）；手玩验收口径见 [docs/M2_手玩检查单.md](docs/M2_手玩检查单.md)，证据回收用 `Scripts/collect_playtest_log.bat`。
> **2026-12-07 动画全量替换 / 12-12 状态规则**：弃用 Manny 动画内容，改由 `Scripts/Assets/anim_pipeline/` 把 Mixamo FBX 合并为 Y Bot GLB 后导入并重定向；`ATCCharacterBase` 新增 0.1s 移动状态机（探索四向走/跑、潜行、战斗持械/弩手瞄准）、回合机动作事件触发 + `DT_CombatActions.csv` 的 `AnimationSlots` 选槽、受击分级/死亡定格/起身、低模武器挂件。状态机制统一由 `DT_StatusRules.csv` + `UTCStatusRuleCatalog` 驱动，详见 [docs/07_角色动画体系.md](docs/07_角色动画体系.md) 与 [docs/02 §5.4](docs/02_模块接口与数据契约.md#54-状态规则表-dt_statusrulescsv2026-12-12-落地)。
> **2026-12-04~05 实机反馈闭环（13 项）**：表现层改为真实粒子 + 伤害跳字 + 命中顿帧 + 镜头跟随/震屏；远程不再替玩家冲锋、动画禁根运动 + 格心锚定、借机攻击（含单格移动）、状态回合到期（倒地会起身）、受击特效强制回收、UI 输入遮罩、右键单位观察、战况日志记录具体动作、敌我角色种子表统一。
> **目标引擎**：Unreal Engine 5.6.1（`++UE5+Release-5.6` / CL `44394996`，两端共用版本基线）；设备A为 `D:\UnrealEngine\UE_5.6`，设备B（当前设备）为 `D:\UnrealEngine\UE_5.6`（`F:` 布局已于 2026-12-02 移除，见 §5.3），详见 [§五 双设备环境与隔离规约](#五双设备环境与隔离规约2026-12-02)。
> **核心技术栈**：`UE 5.6 C++` + `GAS (GameplayAbilities)` + `SUDS`（分支对话底座）+ `EnhancedInput` + `NavMesh`（探索）+ `自研 150cm 多层网格`（战斗）+ `Listen Server 联机支持`
> **更新日期**：2026-12-12

---

## 一、文档体系总览（唯一信源索引）

本体系已将前期复盘经验、开工避坑清单与项目开发规划整合为 **7 份现行核心规范 + 1 份手玩验收检查单 + 1 份只读历史归档**。下级 Agent 与人类开发者一律以 `docs/01` ~ `docs/07` 与 `docs/M2_手玩检查单.md` 为准，**严禁将 `Z_参考归档` 中的 CausalWorld 业务架构直接套用于本项目**。

| 编号 | 文档路径 | 定位与职责 | 核心读者 |
|---|---|---|---|
| **00** | [README.md](README.md) | 总览入口、信源裁决优先级、角色阅读路径 | 全员 |
| **01** | [docs/01_总体架构与技术决策.md](docs/01_总体架构与技术决策.md) | 引擎与 `UE-SUDS` 版本核验、核心架构决策（ADR-01~07）、11 模块 DAG 划分、端到端数据流 | 架构师、全员 |
| **02** | [docs/02_模块接口与数据契约.md](docs/02_模块接口与数据契约.md) | `TCCore` 冻结结构体/服务接口、RPC 边界、GAS 属性与状态契约、DataAsset/Tag/SUDS/存档 Schema | 并行模块开发 Agent |
| **03** | [docs/03_核心子系统与联机设计.md](docs/03_核心子系统与联机设计.md) | D&D 5e+GAS 回合驱动设计、DE 叙事精髓×跑团自由度、`NavMesh↔Grid` 切换状态机、多人联机复制与增量存档 | RPG/对话/网格/战斗/联机 Agent |
| **04** | [docs/04_场景设计与Agent关卡开发指南.md](docs/04_场景设计与Agent关卡开发指南.md) | 网格对齐空间规范、高低差/掩体/屋顶遮挡、多人出生点、Agent Editor Python 烘焙流水线与一致性巡检 | 关卡 Agent、策划、QA |
| **05** | [docs/05_工程规范与避坑检查清单.md](docs/05_工程规范与避坑检查清单.md) | 本地环境 Gate 0–4 检查单、C++/输入/UI/动画/脚本/双闭环测试规范、症状速查与代码评审红线 | 全员、Code Reviewer |
| **06** | [docs/06_里程碑Roadmap与Agent分发规约.md](docs/06_里程碑Roadmap与Agent分发规约.md) | M0→M5 里程碑路线（先垂直切片后横向铺系统）、可验证验收标准、下级 Agent 任务分发包模板 | 指挥者、QA |
| **07** | [docs/07_角色动画体系.md](docs/07_角色动画体系.md) | Mixamo FBX→GLB→重定向管线、32 槽位表、移动状态机、动作映射、武器代理、动画验证与已知限制 | 动画/角色 Agent、QA |
| **M2** | [docs/M2_手玩检查单.md](docs/M2_手玩检查单.md) | 5 分钟双路线手玩检查单：准备 → 车卡 → 社交路线 → 战斗路线 → 面板走查 → 日志回收（含判废条件） | 指挥者、QA |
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

### 5.3 设备B（当前设备，2026-12-03 复测 / 2026-12-06 复核）

> 本节以 **2026-12-03 实测 + 2026-12-06 复核**为准；12-02 的旧值若已失效，在「备注」列显式标注，避免新旧两套环境事实并存。

| 项 | 实测 | 备注 / 处理动作 |
|---|---|---|
| 主机/系统 | `DESKTOP-7KD0UHE`；**Windows 10 专业版** 19045 x64；12 逻辑核 / 15.9GB RAM（2026-12-06 复核；12-03 记录的 `LAPTOP-OJV03A5F` + 家庭中文版为误记，已纠正） | 编译仍须 `-WaitMutex -NoHotReload` |
| 工程根 | `E:\llmUsage\TheChiBaCity` | 12-02 曾在 `E:\E-Download\TheChiBaCity`，现已迁移；与A端靠版本控制同步，禁止复制本机配置 |
| 引擎 | `D:\UnrealEngine\UE_5.6`，`Build.version` = 5.6.1 / CL `44394996` / `++UE5+Release-5.6` | **12-02 记录的 `F:\UnrealEngine\UE_5.6` 已不存在**，本机布局回到与 §5.2 设备A一致；脚本按 `UE_ENGINE_ROOT` → `D:` → `F:` 探测 |
| `UE_ENGINE_ROOT` / `UE_SDKS_ROOT` | 用户级 `UE_ENGINE_ROOT` **未设置**（脚本回退命中 `D:`）；`UE_SDKS_ROOT=E:\UE_AutoSDK` 也不存在 | 不强制设置；任何脚本不得写死盘符；**均不入仓库** |
| 工具链 | VS2022 `D:\Program Files\Microsoft Visual Studio\2022`（MSVC `14.44.35207` + WinSDK `10.0.26100.0`），`vswhere` 可查 | 12-02 走的 AutoSDK 方案本机已不适用；UBT 报「非首选编译器版本」仅为告警，`Build.bat` 0 错误为准 |
| `BuildConfiguration.xml` | `bAllowUBAExecutor=false`、`MaxParallelActions=2`、`MemoryPerActionBytes=0`、`bUseUnityBuild=true`、`bUseAdaptiveUnityBuild=true` | 12-02 的 `6` / 12-03 白天的 `8` 均偏低或偏高：本机 12 核但仅 16GB，`8` 路并行会触发子进程创建失败并伪装成 `code 5`，**现取 `2`**；原文件备份为 `BuildConfiguration.xml.bak_parallel`；实测增量编译 6~12s |
| 磁盘（介质已核实） | `C:` 200G / `D:` 732G → **NVMe（KIOXIA EXCERIA PLUS G2 1TB）**；`E:` 466G → **机械盘（WDC WD5000AAKX 500G SATA）**；余量（2026-12-06 实测）C **17G** / D **109G** / E **131G** | **12-02「物理盘为两块 NVMe SSD」结论作废**；工程本体留在 `E:`，但 `Intermediate` 已 Junction 到 `D:\TheChiBaCity_Build\Intermediate`（同 CausalWorld 的做法），构建产物不再落机械盘；`C:` 余量已降到 17G，清理 DDC/缓存前先确认不是在用状态 |
| SUDS 源 | `Plugins/SUDS` @ `https://github.com/sinbad/SUDS` commit `8b36640df715cfb703746bb032140bad0766f2de`，3 模块编译通过 | 与 12-02 一致，版本锚点不变 |
| MCP / 外部插件 | `E:\llmUsage\Unreal_mcp` 目录仍在但 `.uproject` **未引用**；无 `EngineWire`，未写死本机插件目录 | 与 12-02 一致；本机 MCP/插件配置不入库 |

### 5.4 隔离铁律

1. **禁止写死盘符**：共享脚本与文档只用 `<ProjectRoot>` / `<UE_ENGINE_ROOT>` 占位；`D:`/`F:` 仅出现在各端环境表中，探测顺序为 `UE_ENGINE_ROOT` → `D:\UnrealEngine\UE_5.6` → `F:\UnrealEngine\UE_5.6`（历史回退，当前两端均命中 `D:`）。
2. **环境变量本地化**：`UE_ENGINE_ROOT`、`UE_SDKS_ROOT`、`BuildConfiguration.xml`、AutoSDK、MCP/EngineWire 配置一律各端本地维护并忽略提交。
3. **插件靠外部版本锚点同步**：SUDS 以外部仓库的**固定 URL + Commit/Tag** 为唯一版本源（选定后登记到本节）；两端各自获取并组装到 `Plugins/SUDS/`，用 `SUDSTest` 校验，不引用对方本机路径。
4. **表述规范**：后续文档写“设备A/设备B”；单独出现“本机”时指读者当前所在设备，环境结论必须附实测日期与设备名。
5. **变更留痕**：环境事实只更新本节与 `docs/01` §2；A/B 各自维护自己那一列，不替对方“推测”实测值。

### 5.5 当前阶段状态（2026-12-12 更新）

* **M0 已交付**：`Scripts/build.bat` 全量编译 `Result: Succeeded`（退出码 0）；`-game -nullrhi -unattended -nosplash` 启动退出码 0；`SUDSTest` PASS。
* **M1 已交付**：11 个模块（9 Runtime：L0–L3 共 8 + 主壳 `TheChiBaCity`；另 `TCAutomation` + `TheChiBaCityEditor`）编译通过；`TCCore` 契约、L1 三模块（World/RPG/Grid）与 L2/L3 骨架可运行。
* **M2 / M3 核心重构已交付**：
  * **关卡与数据**：`L_VS_DockyardGate.umap` 由 `bake_vs_dockyard.py` 幂等产出（**139 Actor**（2026-12-06 环境换装后；12-03 白盒时为 34）/ 运行时烘焙 **200** 战斗格，2026-12-03 实测 / 4 出生点 / 7 探针机位 / 6 层 Outliner）；`DT_Skills`(18) / `DT_Backgrounds`(6) / `D_VS_GateGuard.sud` / `DT_Checks_VS` 已入库，`NPC_DockGuard_01` 与增强版 `Cont_Supply_01`（含指环/短剑/金币/线索账本/治疗药水）可正常交互。
  * **战斗规则与前后台重构**：
    * 补齐 GAS `UTCDamageExecution` (`ExecCalc`)、`UTCGE_Damage_Instant`、`UTCGE_Healing_Instant` 与 UE 5.6 `UTargetTagsGameplayEffectComponent` 规范状态 GE（`Bless`/`Burning`/`Dodging`/`Disengaged`/`Prone`/`HighGround`），`UTCAttributeSet` 支持 `TempHealth` 优先吸收伤害与 `Dash` 移动上限翻倍；
    * 新增 `UTCCombatActionCatalog` 与 `Content/Data/DT_CombatActions.csv`（**17 条定义：16 条玩家动作 + AI 处决 `CoupDeGrace`**；玩家动作含 `Attack`、`RangedAttack`、`PowerStrike`、`Shove`、`BlindingStrike`、`SacredFlame`、`CureWounds`、`HealingWord`、`Bless`、`HoldPerson`、`FireBomb` 1 格 AoE、`PoisonBomb`、`UsePotion`、`Dash`、`Disengage`、`Dodge`）及 `UTCItemCatalog`（14 件物品与装备系统：武器/护甲/盾牌/饰品自动重算 AC 与武器骰），并实现全 5e 优势/劣势抵消、高地 `+2`、半/3/4/全掩体、祝福 `+1d4` 与燃烧 `1d4` 回合初结算；
    * 新增 `Content/Data/DT_StatusRules.csv`（**19 条状态 / 22 列**）与 `UTCStatusRuleCatalog`：被控单位的行动/移动/反应、攻击优劣势、近战自动重击、属性检定劣势、力量/敏捷豁免自动失败与敏捷豁免劣势全部读同一张规则表；回合机、攻击求解、AI、HUD 状态短名与颜色共用该数据源，不再按状态名写 if 链；
    * 修复足底坐标原点偏高导致的射线越掩体 Bug 与 `FTCCellCoord::IsValid()` 将 `X=-1`/`Y=-1` 中心行列误判为 `INDEX_NONE` 的坐标 Bug；前端支持鼠标实时悬停命中率/伤害区间/掩体/借机威胁格预测、路径折线、AoE 预览与调试射线反馈、`[1-9]` 选招+点击释放、战时 AI 高地/掩体/推撞决策及 `0.45s` 动作停顿。
  * **完整游戏标准模块化 UI（0-Tick Slate + 头顶 3D 铭牌）**：
    * 按黑曜石+暗金视觉规范拆分为 `TCUIStyle`、`STCInventoryPanel`（纸娃娃装备槽 + 分类筛选 + 详情检查 + 负重/金币）、`STCCharacterSheetPanel`（六维/AC 拆解 + `DT_Skills` 18 项技能与内心声线 + 战斗技能法术书）、`STCQuestJournalPanel`（任务阶段/线索事实/守卫警戒）、`STCLootPanel`（箱子与阵亡尸体战利品弹窗）、`STCPauseMenuPanel`（3 槽原子存读档）及重构 `STCHUDOverlayWidget`（BG3 风格先攻条、小队卡、动作经济点、实时悬停预测卡、1–9 技能栏与可折叠战况日志）；
    * 场景角色接入屏幕空间 `UWidgetComponent` 头顶动态血条与状态铭牌（`-nullrhi`/`-TCVisualProbes` 下自动跳过）。
  * **潜行姿态**：`bCanCrouch` + 胶囊蹲伏 + `ABP_Crouch` + `MM_Standing_To_Crouch` / `MM_Crouch_To_Stand` 过渡蒙太奇。
  * **验收**：**9** 套无头回归全 PASS（`Status=PASS`，`SuiteCount=9`，`FailureCount=0`）；`CompileAllBlueprints` 0 错误 0 警告；6 机位 SceneCapture 探针退出码 0；战斗 HUD / 背包 / 角色属性 1600×900 实机截图核验通过。
* **2026-12-03 实机 P0 修复（战斗视线 / 可行走烘焙）**：实机复现「点击敌人无反应」「移动范围只有一条走廊」两个阻断问题，根因与处置：
  * **攻击恒判全掩体**：`UTCTacticalVisionService::QueryVisionAndCover` 的采样射线从「脚底+90/150cm」射向目标胸/头，端点落在目标胶囊内部；角色胶囊对 `ECC_TC_CombatLOS`（`GameTraceChannel1`，默认 Block）是阻挡体，6/6 采样全遮挡 → 任何攻击都返回 `TotalCover`，反馈固定为「视线被全掩体阻挡」。修复：`ATCCharacterBase` 构造中对胶囊 `SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Ignore)`（5e 语义下角色不作为掩体）。修复后同一场景反馈恢复正常：「超出触及/射程（3 格 > 1 格）」。
  * **移动范围退化成 1 格宽走廊**：`UTCGridSubsystem::IsCellBlockedByObstacle` 用 `ECC_WorldStatic` **通道**做重叠查询，而 `Pawn` 胶囊对该通道为 Block；网格烘焙发生在 `BeginPlay`（小队正站在棋盘上），于是每个角色 120×120×180 的探测盒把自身与相邻格永久烘成不可行走。修复：改为 `OverlapMultiByObjectType`（仅 `WorldStatic` + `WorldDynamic`），Pawn 自然排除。实测同一格位可达格 **18 → 36**，被误判的邻格与对角邻格全部恢复，`RefreshDynamicObstacles` 的「可通行性变化」由 3 降为 0。
  * 新增 `-TCTurnDiag` 命令行开关（`UTCTurnManagerSubsystem`）：玩家回合开始时打印所在格、预算、可达格数、8 向邻格 `walkable/occupant/代价` 与不可走格的**阻挡 Actor 名单**；移动提案被拒时额外打印目标格诊断与无预算上限寻路结果。默认静默，仅在带参时输出。
  * 补齐生成资产：`Content/Data/DT_Skills.uasset` / `DT_Backgrounds.uasset` 原缺失（仅 CSV），日志持续报 `Failed to find object` 且角色表 18 技能为空；已跑 `import_data_tables.py` 生成（产物按 §5.6 不入库）。
  * **验收**：`Scripts/build.bat` 退出码 0；无头回归 `Status=PASS` / `SuiteCount=9` / `FailureCount=0`；`-TCDemoCombat` 实跑确认守方与玩家攻击不再被全掩体拦截、可走范围恢复正常。
* **联机**：`ListenServer + 1 Client` PIE 冒烟**暂缓**（当前优先级为单人可玩）；RPC 归属校验（含装备/卸装/消耗品/拾取/存读档/取消专注/离开对话 Server RPC）、`FTCDialogueClientView` 下发、GAS `Mixed/Minimal` 分级代码已就位。
* **2026-12-03 夜间增补（表现层与交互）**：
  * **战斗表现层占位特效**：新增 `ATCCombatEffectActor`（`TCCombat`）+ `TCCombatVFX` 入口，以粒子/光效表达（本条为 12-03 当时口径，**12-04 已改为真实粒子**）「抛掷 → 落点爆炸 / 命中火花 / 治疗光团」；`FireBomb` 现在真的把一瓶东西沿抛物线扔到目标格再炸开（伤害仍在服务端即时结算，动画只负责读得懂）；命中/未命中/治疗经 `Cue::CombatHit/CombatMiss/CombatHeal` 世界事件驱动，保持 `TCRPG`（L1）不反向依赖 `TCCombat`（L2）；`bReplicates=true` + 参数 OnRep，Listen Server 客户端本地重放同一段动画。`-nullrhi` / `-TCVisualProbes` / 专用服务端自动跳过。
  * **对话控制台**（**已于 12-06 重做为 1480 双栏控制台，见第五/六轮；以下为当时的 1080 版口径**）：加宽到 1080、回显最近 3 句历史（被动旁白用声线色）、当前台词 15px 强调、检定横幅改为「d20 骰面 + 加值 + 辅助骰 + 优/劣势 + DC + 结果 + 构成拆解」、选项最多 6 条且锁态原因内联、新增「离开 [Esc]」（`Server_EndDialogue` RPC）。
  * **背包**：列表加「已装备」标记与悬浮说明、负重改为进度条（>75% 黄 / 超重红并提示）、详情显示槽位与「将替换：XXX」对比、已装备物品可直接卸下、底部补交互提示与件数统计。
  * **确定性修复**：战斗骰子种子不再混入 `World->GetTimeSeconds()`，改由 `R<轮>:S<序号>:<Ability>` 上下文派生（`TurnActionSequence` 每回合归零），符合 `docs/03 §5` 反 S/L 口径。
  * **门禁口径修复**：`VS_LevelBakeAndGridCoverage` 改读 `GetBakedCellCount()`，回归摘要由「225 格」纠正为 **200 格**（与 `[Grid] 烘焙单元 200 个` 一致），不再被共享 World 里测试格污染。
  * **验收**：`Scripts/build.bat` 退出码 0；无头回归 `Status=PASS` / `SuiteCount=9` / `FailureCount=0`；`-TCDemoDialogue` / `-TCDemoInventory` / `-TCDemoCombat` / `-TCDemoFireBomb` 四组 1600×900 截图核验通过（对话含检定拆解、背包三栏、烈火瓶飞行帧与爆炸帧）。
* **2026-12-05 实机反馈修复（8 项）**：
  * **远程不再替玩家冲锋**：`Server_AttackOrApproachTarget` 只对近战动作（`Attack`/`PowerStrike`/`Shove`）自动接近；远程/法术超出射程一律原地提示「超出射程（N 格）」。智能点击未选招时固定走"接近 + 近战"，不再因 `Combat.Ranged` 标签改走射击。
  * **动画位移与格子错位**：所有动画播放入口（攻击/受击/潜行过渡/ABP 切换）统一 `SetRootMotionMode(IgnoreRootMotion)`；`UTCCombatMovementComponent` 新增待机**格心锚定**（>6cm 缓慢拉回、>45cm 直接复位并告警），位移只由代码驱动。
  * **UI 鼠标穿透**：新增 L0 `UTCInputGateSubsystem`（模态/动词菜单/对话登记阻塞源），`ATCPlayerController` 的所有世界输入统一读闸门；HUD 增加整屏模态遮罩（`SBorder` 消费点击 + 暗色 scrim）。数字热键在面板打开时不再落到技能栏。
  * **单位观察面板（右键敌人/自己）**：新增 `STCUnitInspectPanel` + `ETCModalType::UnitInspect`，展示生命/AC/六维/**状态效果（含剩余轮数）**/装备/物资；数据全部来自与小队角色卡相同的 ASC + WorldLedger 通路。
  * **粒子不再残留**：StarterContent 的 `P_Fire`/`P_Smoke`/`P_Ambient_Dust`/`P_Steam_Lit` 为循环发射，`SpawnEmitterAtLocation` 的自动销毁永不触发；改为按效果给宿主 Actor 设 `LifeSpan`（火花 1.2s / 爆炸 1.8s / 烟 2.2s）。
  * **推倒有表现**：`ATCCharacterBase` 订阅 `State.Prone` 标签变化 → 网格前倾 80° + 抬升落地 + 扬尘 + 「倒地！」跳字（敌我同一路径），解除时复原；推撞成功额外广播 `WorldEvent.StatusChanged`。
  * **战况日志写具体行为**：新增 `WorldEvent.CombatAction`（`PayloadName = AbilityId`），日志显示「[行动] 调查员 使用「远程射击」→ 码头守卫队长」，并补「[状态] XX 倒地（挂载）」。
  * **敌我框架统一**：`UTCItemCatalog` 新增 **角色种子表**（`FTCCharacterSeed`：档案 + 装备 + 初始物资 + 徽标字），玩家/队友/守卫同表查询；`InitStarterEquipmentAndInventory` 由 if 链改为表驱动，**敌人也有了装备栏与武器数据**（AC/武器骰走同一套公式），`GetEntityBadgeChar` 不再按 `Guard` 前缀猜身份。
  * **验收**：`Scripts/build.bat` 退出码 0；无头回归 `Status=PASS` / `SuiteCount=9` / `FailureCount=0`；`-TCDemoInspect` 与 `-TCDemoProne` 1600×900 截图核验通过（观察面板状态区显示「倒地 · 近战受击有优势」，守卫呈倒地姿态并弹出「倒地！」）。
* **2026-12-05 二轮（实机反馈 5 项）**：
  * **借机攻击补全**：① `UTCCombatMovementComponent::AdvanceWaypoint` 把"进入威胁格"判定挪到"路径结束"之前——旧实现**只走一格永远不会触发借机**（直接被 `FinishPath` 短路）；② `ResumeAfterReactionWindow` 不再二次 `AdvanceWaypoint`（会跳过一个格子）；③ `CollectReactionReactors` 的 1.6 格距离判定改为以**离开时的格子**为基准（原来用移动后的位置，走 2 格以上时距离恒超阈值，敌人的反应点永远白留）。回归补 `单格移动必须挂起断点` 断言（此前只测 3 格路径，属盲区）。
  * **头顶血条跟随治疗**：`ATCCharacterBase` 订阅 `Health/TempHealth/MaxHealth` 的 `GetGameplayAttributeValueChangeDelegate`，伤害/治疗/临时生命/复活任何来源都会刷新铭牌（旧实现只挂 `OnDamaged`，回血后头顶数字不动）。
  * **受击特效不再常驻**：① 弩矢（`RadiusCm<=0`）落地只出火花，不再调用 `PlayExplosion`——旧实现每次远程射击都在目标身上炸一团火+烟，连射时读作"永不熄灭"；② 所有 StarterContent 粒子（含循环发射的 `P_Fire/P_Smoke/P_Ambient_Dust/P_Steam_Lit`）一律给宿主 `SetLifeSpan` 强制回收，命中火花 0.5s / 暴击 0.7s / 治疗 0.8s / 爆炸 1.1~1.2s；③ 规模上调让命中更醒目（火花 1.35、暴击 2.1、爆炸按半径 180 换算）。
  * **战术覆盖层质感**：地面色块加 1.6px 描边（只铺色会糊成一片），俯视角下仍能读出一格一格。
  * **文案瘦身**：观察面板去掉"敌我同源/容器账本"这类实现说明，只留玩家需要的信息（状态 / 装备 / 物资）。
  * **验收**：`Scripts/build.bat` 退出码 0；回归 `Status=PASS` / `9/9` / `FailureCount=0`（**当时口径；现行基线 14/14**；含新增单格借机断言）；`FireBombCheck`（落点火焰）与 `FireBombGone`（6s 后完全干净）两帧对比核验特效已回收。
* **2026-12-05 三轮（弩矢火花残留 / 倒地不消失）**：
  * **火花残留**：`SpawnFX` 改为"宿主 `LifeSpan` + 独立定时器强制 `DeactivateSystem + KillParticlesForced + 销毁"双保险——旧实现只给 `SpawnEmitterAtLocation` 返回组件的宿主设寿命，宿主归属不确定时会静默失效（电火花就一直挂在场上）。`-TCDemoImpact` 增加残留审计日志，实测"特效触发 3.6s 后场上残留粒子宿主：0"。
  * **倒地不消失**：① 回合机**从不分发 `OnTargetTurnEnd`**（只跑 `OnSourceTurnStart/End` 与 `OnRoundStart`），而 Shove 的 Prone 正好登记在这个相位 → 永久挂载；现补发 `OnTargetTurnEnd`（以及 `OnTargetTurnStart`）。② 到期时除删除 GE 句柄外，再按 `ConditionTag` 调用 `RemoveActiveEffectsWithGrantedTags` 兜底（句柄失配时只删句柄会留下"标签还在、角色永远倒地"）。③ `AdvanceTurn` 加**重入锁**（AI 结束回合与玩家推进同帧触发会重复扣减剩余轮数）。实测：AI 推倒调查员后，其回合结束即 `[Pose] 起身` + `[ASC] 回合状态 Prone 到期移除（剩余标签=0）`。
  * **验收**：编译退出码 0；回归 `PASS / 9` / `0`；`-TCDemoImpact` 残留审计 0；`-TCDemoProne` 姿态截图仍正常。
* **2026-12-05 审计 + 修复（G1~G8）**：先做全项目只读审计（148 个源文件 / 全部文档 / 回归与探针产物），确认 **18 项缺陷**（P1 六项）后按组修复，逐组编译 + 回归验证。
  * **规则层（TCRPG）**：`Help` 的优势真正进入检定（原来界面按优势显示、实际挑普通 `1d20`）；攻击骰种子补入攻击者 GUID（同轮两人同目标不再取到同一骰面）；专注打断改为按"施法者来源"跨 ASC 清理队友身上的祝福（原来牧师受伤只清自己）；卸下护甲 AC 回落到天然 AC；燃烧 / 神导 / 专注豁免三处漏网种子全部归口到 `SaveSeed`；`TickTurnEffects` 重复粘贴的清除代码收敛为 `RemoveRegisteredTurnEffect`。
  * **回合机（TCCombat）**：被拒提案不再推进 `TurnActionSequence`（堵住"提交必被拒的法术免费重掷"）；奇袭阵营判定改为"只让对方受惊"；阵亡单位实时让出回合（`SyncCombatantAlive` + `OnCombatantDeathDeferred` + 兜底计时器）；`AdvanceTurn` 拆持锁外壳 / 无锁实现，修重入锁卡死跳人；借机致死推进卡回合；战后清全部回合内状态；AoE 按层过滤；烈火瓶跨层爆炸。
  * **存档（TCWorld）**：主档结构损坏或版本不符回退 `.bak`、校验和不符按防篡改拒绝；死亡改为 `Dead` 布尔 + `State.Dead` 标签驱动（读档即复活、死亡可持久）；对话进度完整恢复（`FSUDSValue` 非反射，改自定义 JSON 编解码）；战斗中禁存档、读档前 `AbortCombat` 并广播 `WorldEvent.SaveLoaded`。
  * **存档位系统**：`TC_Slot_00~02` 手动 + `TC_Auto_01~03` 自动滚动（读档时以负数编码），`ReadSlotInfo` 只读 Header 出摘要；两段式确认覆盖/删除；检查点自动存档（战斗胜利 / 门解锁 / 任务推进触发，全局 10s 冷却）。
  * **交互（TCInteraction）**：交互/搜刮/偷窃补 260cm 同层距离校验；撬锁要求盗贼工具；战斗内攻击性交互消耗主行动；潜行发现重构（500cm 贴脸必暴露 + 隐匿对抗 + 一次可见期只掰一次 + NPC 300cm 转身）；多个 Server RPC 补归属校验（`CanControlCharacter` / `IsPartyInventoryOperator` / `HasSaveAuthority`）；定时器 lambda 统一 `TWeakObjectPtr`。
  * **内容与关卡**：门支持 `AdditionalUnlockFacts`（社交放行即无钥匙开门，修"社交路线成功却不开门"）；新增服务端出口区 `ATCExitZone`（`DockGate_Open` 成立即结算 `VS_DockGate_Cleared` + 自动存档 + `LevelCompleted`），`STCLevelCompletePanel` 按账本事实归纳通关路线；烘焙补南侧围栏与 40cm 门缝（窄于胶囊、无 NavMesh）。
  * **任务子系统**：`TCQuestDataAsset` 阶段机（`CompletionEventTag` / `RequiredFact` / `NextStageId` / `CompletionFact`），事件驱动 + 事实对账双轨推进（读档与每次世界事件后 `ReconcileWithLedger`，单次每任务最多推进 16 阶段防环），任务日志改从子系统取数。
  * **自动化**：新增 `VS_RulesIntegrity` / `VS_SaveAndTurnIntegrity` 两套件填盲区（套件 9 → **11**）；探针加**亮度门禁**（1280×720 抽样均值须落在 `[12,210]`，可用 `-TCProbeMinLuma/MaxLuma` 覆盖，近黑=`PSO` 未预热/捕获失败/灯光丢失，近白=过曝）；新增 `Scripts/lint_suds.py`（纯 Python 3、E01–E11 / W01–W07、`--json` / `--strict`），并作为 `Run_Regression.bat` 的前置步；回归存档目录隔离到 `SaveGames_Regression`；顺手修掉"`FSUDSValue` 导不出字段导致对话变量往返从未成功"这一真实 bug。
* **2026-12-06 续做（G7-d/e/f + G8）**：
  * **困难地形落地（G7-d 之一）**：契约里早有 `bDifficultTerrain` 却没人消费——`GetNeighbors` 现在按 `DifficultTerrainCostMultiplier=2` 计算"进入"代价（爬坡附加代价不翻倍），寻路与可达查询共用同一边权，因此移动预算、可达高亮、AI 判断同时收紧；新增 `ATCDifficultTerrainZone`（纯语义盒体，`NoCollision`、不进碰撞与导航）由网格子系统在烘焙后反查归属格，注册顺序无关（区先注册/格后烘焙、格先烘焙/区后注册都重算一遍）；烘焙脚本在通往铁门的地面摆了 `Env_MudPuddle_00`（4cm 薄水片，`NoCollision`，仅表现）+ `DifficultZone_MudPuddle`，实测 **9 格**困难地形，总烘焙格数仍为 **200**。
  * **中毒状态补玩法来源（G7-d 之二）**：`State.Condition.Poisoned` 此前只有 GE 定义、仅回归用例施加；新增投掷消耗品 **蛇涎毒瓶**（`Bomb_PoisonVial` → 动作 `PoisonBomb`，6 格射程 / 1 格 AoE，范围内单位 DC 13 体质豁免，失败受 `1d4` 毒素伤害并中毒 2 轮），与烈火瓶共用一条投掷管线（取格、预览、落点表现），毒瓶走毒绿拖尾；豁免与伤害均派生自"存档种子 → 动作种子 → 目标级子种子（`Save`/`Dmg`）"，不混入墙钟时间。
  * **死代码清理（G7-e）**：删除从未被施加的 `UTCGE_Cover_Half` / `UTCGE_Cover_ThreeQuarters`、零引用的 `UTCPassiveDirector`、`FTCGridPathFilter::bAllowFall`、`FTCGridPathResult::OpportunityAttackCells`；**`OnPlayerHUDDirty` 经核实仍被 `ATCGameMode` 订阅，保留**（审计清单里的这条是误判）。
  * **全量复验（G7-f）**：`Scripts/build.bat` → `Result: Succeeded`；`Run_Regression.bat` → SUDS Lint **0 错误 0 警告**、`Status=PASS` / `SuiteCount=11` / `FailureCount=0`；`Run_Visual_Probes.bat` → 退出码 0、`ShotCount=6`、均值 **157.8~190.7** 全部过门禁；`Saved/TheChiBaCity/SaveGames` 无测试残留。
  * **出口区视觉盲区补位（2026-12-06 晚）**：旧 6 机位全对着码头中央/高台，出口与围栏从未入镜。新增 `Probe_07_ExitGate`——门扇是"X 向 20cm 厚、Y 向 200cm 宽"的板、正面朝西，斜角只能看到 20cm 侧边（第一版栽在这），最终改为从西侧正面平视，一帧内同时读到门扇、双侧门柱、门后围栏与出口空地；烘焙机位断言同步提到 **≥ 7**，实测 `ShotCount=7`、均值 **154~191**（12-06 当时；12-07 黄昏调色后为 97.7~123.2）全过门禁。
  * **网格/场景搭建模式整改（2026-12-06）**：新增 `-TCGridAudit` 审计通道（导出 `Saved/GridAudit.csv`：每格坐标/层/格面/可走/困难/占格/阻挡 Actor），用真实数据定位出三类"摆放与网格不同拍"的问题并修正：
    * **箱子附近一片空白**：旧掩体摆在格线交点（`-300,±450`），120cm 的箱子离四个格心都只有 75cm，「格心 ±60」探测盒同时盖住 2×2 格心 → 一箱判死 4 格；改为对齐格心（`-225,±525`）后一箱只占 1 格。
    * **楼梯格子覆盖错乱**：旧台阶 60cm 宽 × 4 级，与 150cm 格不同拍，只有 2 个踏面落在格心（Z=45/135）、Z=90/180 不存在；改为「一格一阶」：踏面 150cm、阶高 45cm（≤60 直接跨步），四阶各 2 格，第 4 阶与高台 200cm 差 20cm。
    * **出口进不去**：`ATCExitZone` 是 `QueryOnly + WorldDynamic` 的触发盒，被按对象类型查询当成实体障碍，把出口脚下 2 格烘成不可走；可通行判定改为「对 `Pawn` 是否 `Block`」过滤，触发器不再参与。
    * **道具顶面不再生成格子**：新增 `TCNoWalkSurface` 契约（烘焙射线忽略这些 Actor），否则对齐后的掩体会在 100/155/240cm 高度长出"可站立的箱顶/墙头"。注意不能在命中回调里 `continue`——`LineTraceMultiByChannel` 遇首个 blocking hit 即终止，会连带让箱子脚下那格消失（实测少 8 格）。
    * **结果**：200 格 → **192 可走 / 8 不可走**（1 掩体=1 格、四阶楼梯各 2 格、高台 24 格），回归 11/11、探针 7/7 全绿。契约已固化到 `docs/04 §3.3`。
  * **对话优先的交互（2026-12-06）**：点 NPC 直接进对话，不再先弹"交谈/扒窃/进入战斗"三选一——三条路各有去处：**扒窃**写成对话内选项「趁他絮叨，手悄悄探向他的腰带」（复用角色自身的巧手 vs 被动察觉规则，首犯升警戒、再犯入战，与菜单动作同一套逻辑，不会出现"对话能偷、菜单偷不到"）；**动手**仍由红色威胁检定承载（失败即开战）；**无对话脚本的对象**（箱子/尸体/门）继续走动词菜单兜底。`.sud` Linter 白名单同步登记 `TC_Pickpocket`。
  * **开场车卡（2026-12-06，第八轮后口径）**：关卡开始前弹「创建你的调查员」——**职业卡按 `GetAllClasses()` 的条数铺开**（内置 < `DT_Classes.csv` < `DA_ClassRoster`；当前资产 3 条：战士/游荡者/牧师，加数据即加卡，不再硬编码三张）、**六维在职业模板上做 4 点自由加点**（8–18，实时显示剩余与基础差值）、「名牌字」编辑、**右侧实时预览该配置的开局技能栏**（`AbilityIds` 顺序=槽位顺序，未定义动作标红）；确认后写入角色卡并**延后初始化**角色，结果最高优先级覆盖 CSV/资产并随存档持久化（`PlayerCard`），读档仍是所选职业。无头回归/探针/`-TCDemoSkipCreation` 自动跳过；`-TCDemoCreate=Cleric` 自动确认供截图核验。
  * **角色卡数据化（2026-12-06）**：把"按 EntityId 写死 if/else"的角色初始化全部搬到数据层——六维、熟练技能、装备栏、初始物资、可用动作集、散标签、对话接线、阵营。三条通道按优先级合并：**代码内置表 < `Content/Data/DT_Characters.csv` < `/Game/Data/DA_CharacterRoster`**，资产/CSV 缺失时自动回退内置表（回归与无资产新检出都不依赖外部文件）。`DT_Classes.csv` 现提供 3 条职业（战士/游荡者/牧师），车卡按条数铺卡、加数据即加卡；`VS_RulesIntegrity` 用"只存在于 CSV 的 `FactionTagName=Enemy`"自证通道真的生效，而不是静默回退。
  * **关闭 AndroidFileServer（2026-12-06）**：本项目不走 Android 打包，`bEnablePlugin` 改 `False`、`bAllowNetworkConnection` 改 `False`，`SecurityToken` 已换成新值（旧值 `D569...` 视为已泄露）。**说明**：`Config/DefaultEngine.ini` 里该键仍会被编辑器自动写回，但插件关闭、不监听网络，token 不参与运行；后续可评估把整段配置移到本地 `Saved/Config` 或直接删键。
* **2026-12-06 第五轮（全界面视觉统一改版）**：
  * **设计语言落到代码**：`TCUIStyle` 重写为"深水档案盒"——近黑蓝底、1px 发丝边、只在结构线（标题下 / 选中项左 / 分区之间）用暖金；新增 `Font(字号,粗细,字距)` 统一字体入口、`MakeSectionLabel`（小字大写感 + 右侧发丝线 + 尾注）、`MakeKeycap`（键位小方块）、`MakePrimaryButton` / `MakeGhostButton`、四态按钮刷子（`GetRowButtonStyle`）与四角短角标；`MakePanel` / `MakeHeaderBar` / `MakePill` / `MakeHPBar` / `MakeActionCard` 全部按新规范重做——**所有既有面板（背包 / 角色表 / 日志 / 拾取 / 暂停 / 观察 / 通关 / 车卡）自动继承新外观**，不再各自一套色块。
  * **对话控制台二次重做**：1480 宽贴底带；顶栏 52×52 双框徽标 + 20pt 姓名 + 加字距注脚 + 键位「Esc」与幽灵按钮；正文区左「叙事」（历史低对比 11pt / 当前台词 20pt 粗体 + 金条 + 宽内边距）右「回应」（44px 行高、24px 序号方牌、尾部技能/DC/成功率/红检定标签、行尾箭头）；检定拆解改为"标签—数值"横带 + 构成一行；无分支时金色主按钮「继续」+ Space 键位提示；底栏协助/神导带状态点。**去掉写死的"码头警岗"场景副标题**（改为通用「交谈 · 第 N 句」）。
  * **车卡三栏重做**：左「职业」竖向列表（条数仍来自数据，带一句风味摘要与武器/生命骰）、中「六维」（22pt 大数字 + 修正值 + 方形 ± 按钮 + 基础值对照 + 剩余点 pill）、右「开局技能栏」（2 列键位格 + 生命/主手/熟练/物资概览）；页脚姓名 + 名牌字（金框）+ 幽灵「沿用默认」+ 金色主按钮「开始冒险」。
  * **HUD 统一**：技能栏槽位改 112×58 方块（键位角标 + 名称 + 消耗/效果，选中金框）；小队卡加外框/头像牌/满宽血条（4px）；战况日志行间发丝线；先攻条与卡内字号统一走 `Font()`；背包 1040→1200、角色表 980→1140。
  * **验收工具**：`-TCHudShotDelay=<秒>` 新增（对话/面板有时序，固定 4s 常错过"选项已出未选择"的帧），用于截图核验。
  * **验收**：编译 `Result: Succeeded`；回归 `Status=PASS` / `11/11` / `FailureCount=0`；对话（含 4 选项帧）、车卡、战斗 HUD、背包、角色表五张 1600×900 截图逐张核验。
* **2026-12-06 第六轮（全屏面板结构统一：骨架 / 分栏 / 表格）**：
  * **结构件进 `TCUIStyle`**：新增 `MakeScreenFrame`（页眉=小标号+大标题+副注+右侧动作 → 发丝线 → 内容 → 发丝线 → 页脚）、`MakeColumn`（分区标题+尾注+内容，可限宽）、`MakeTableHeader` / `MakeTableRow`（等权列、交替底色、悬停、选中金条）、`MakeStatTile`（标签+大数字+副注）。此后全屏面板不再各写一套页眉/列布局。
  * **角色档案重排**：三栏 = 左「身份卡（徽标/姓名/职业背景/生命条）+ 六维数值格 + 护甲与先攻速度熟练格 + 护甲拆解表」、中「18 项技能表（表头：技能/属性/加值/熟练/被动/内心声线，18 行交替底色）」、右「战斗技能书 + 活跃状态」。旧实现的 6 个彩色属性方块与 18 个按钮块全部移除。
  * **背包重排**：三栏 = 左「装备槽（4 槽，点击卸下）+ 负重条」、中「物品表（物品/类别/重量/数量/状态，选中金条，滚动区固定高度）」、右「详情（徽标/名称/类别重量价值/属性摘要/描述）+ 装 备/使用/丢弃动作」；筛选条移到页脚右侧，与提示同一行。
  * **暂停菜单重排**：左「存档卡片 ×6（位号方牌 + 位名 + 时间地点摘要 + 存/读/删；二次确认时整卡转警示色并换成确认/取消）」，右「继续冒险（金色主按钮）+ 操作速查 + 退出（红底）」；旧的“一行四按钮”布局移除。
  * **调查日志重排**：当前目标独立一块，下面三栏「任务 / 物证与事实 / 人物与阵营」，每条记录=标题+状态一行、详情一行，交替底色，三栏给最小高度避免塌成横幅。
  * **核验入口**：`-TCDemoModal` 系列新增 `-TCDemoPause` / `-TCDemoJournal`（与 `-TCDemoInventory` / `-TCDemoCharSheet` 同一实现）。
  * **验收**：编译 `Result: Succeeded`；回归 `Status=PASS` / `11/11` / `FailureCount=0`；角色档案 / 背包 / 暂停 / 日志四张 1600×900 截图逐张核验。
* **2026-12-06 第七轮（剩余三个全屏面板结构化）**：
  * **搜刮**：改为表格式战利品（物品 / 数量 / 重量 / 属性），**整行可点即拿取**，页脚只留一个金色「全部拿取」；空容器给出明确文案。
  * **单位观察**：左栏「生命 / 护甲 / 阵营 数值格 + 摘要 + 状态列表（语义竖条）」，右栏「能力 / 装备 / 物资」三块分区列表；不再把标签与段落堆在一条竖线上。
  * **通关结算**：左「通过路线（结论 + 分支竖条）」，右「本局统计」按「标签：值」拆成两列表格行。
  * **核验入口**：新增 `-TCDemoLoot`（直接打开码头补给箱搜刮面板；观察面板用 `-TCDemoInspect`）。
  * **验收**：编译 `Result: Succeeded`；回归 `Status=PASS` / `11/11` / `FailureCount=0`；搜刮 / 单位观察两张 1600×900 截图核验；通关结算已用 `-TCDemoLevelComplete` 直接按账本汇总开卡完成布局核验（真实通关流程仍待 M2 手玩）。
* **2026-12-06 第八轮（HUD 资源条规格化）**：
  * 回合经济不再是一句拼接文本，改为**资源片**：固定高 26px、左 2px 语义条、标签 9pt 加字距、数值 11pt——`移动 / 主行动 / 附赠 / 反应 / 一环` 五片同规格；可用/已用用语义色而不是符号（●/○ 那套删除）。
  * 资源片与操作按钮之间加 1px 竖分隔：左边"这一回合还有什么"，右边"能做的操作（潜行 / 回中 / 结束回合）"，两组不再混排。
  * 顺带给 `TCHUDOverlayWidget.cpp` 补 `LOCTEXT_NAMESPACE`（该文件此前只用 `TEXT/NSLOCTEXT`，首次用 `LOCTEXT` 会编不过——`LLOCTEXT_NAMESPACE` 未声明）。
  * **验收**：编译 `Result: Succeeded`；回归 `Status=PASS` / `11/11` / `FailureCount=0`；战斗 HUD 1600×900 截图核验。
* **2026-12-06 角色全量换装（Mixamo 五人）**：
  * **P0 修复**：DevAsset 的 Mixamo GLB 根 `Armature` 带 `scale=0.01`（cm→m），Interchange 会把它逐级叠加到每根骨骼导致骨骼缩放趋零（日志 `Scale3D is (nearly) zero`）、网格被压成毫米级。新增 `Scripts/Assets/prepare_mixamo_glb.py` 离线预处理：烘焙根旋转/缩放（骨骼缩放归 1）、重算 IBM、蒙皮网格提到场景根、按目标身高归一化，输出 `Saved/MixamoFixed`。
  * **资产**：`Content/Characters/Mixamo/<Key>/...` 五人——Vanguard（战士）182cm / Akai（游荡者）180cm / Medea（牧师）170cm / Big Vegas（守卫队长）195cm / Ty（高台弩手）190cm，脚底 `foot_z≈0`；每角色 37 个重定向资产（`ABP_Unarmed` / `ABP_Crouch` + 攻击×4 / 受击×3 / 死亡 / 蹲伏过渡×2 及引用）+ `IK_*` / `RTG_*`；`/Game` 根 215 个重定向中间副本已清理。
  * **C++**：`ATCCharacterBase::FTCVisualProfile` 按 EntityId / 职业卡解析外观，逐项资产缺失回退 Manny；`FinalizeDeferredInitialization()` 补 `ApplyCharacterVisuals()`，车卡换职业后同步换模。
  * **验收**：导入 `Saved/import_characters.txt`、重定向 `Saved/retarget_anims.txt`；无头回归 **11/11**、视觉探针 **7/7**、旧导入警告计数 0。
* **2026-12-06 环境换装（CausalWorld）**：
  * **资产**：`Content/Environment/CausalWorld/...` 导入 34 个精选 GLB/glTF（石墙 / 石板 / 木栈道 / 箱桶 / 矮墙 / 铁门 / 吊灯 / 桌椅 / 红蓝旗帜 / 枯树 / 废墟），共享调色板贴图；中世纪黄昏 HDRI 已入库（SkyLight 接入待做）。
  * **关卡**：`bake_vs_dockyard.py` 全量替换白盒方块；掩体保留原碰撞代理盒（`HiddenInGame`）决定遮挡/占格，视觉换 CausalWorld 箱桶；油桶/补给箱补 simple box collision；门扇只做视觉（`NoCollision` + 不影响导航），避免闭门状态把出口 NavMesh 与网格烘死。
  * **风格**：无界 PPV 去饱和 / Color Gain / 对比 / WhiteTemp 5200K / 暗角，太阳 3.0 lux + 天光 0.35 + 雾 0.014。
  * **验证**：视觉探针 **7/7** PASS（均值 120~170），无头回归 **11/11**（200 格 / 困难 9 / 实体 9 / 出生点 4 / 探针 7，与换装前一致）。
* **版本控制**：已 `git init` 并持续提交；`.gitignore` 按 UE 标准覆盖产物/本机配置/生成资产，`.gitattributes` 对二进制启用 Git LFS，详见 [§5.6](#56-版本控制与-git-lfs-规约2026-12-03)。
* **2026-12-06 第四轮（对话系统重做 + 车卡数据化）**：
  * **「对话点不动」的真因**：HUD 整屏 scrim 的判据是 `TopModal != None`，而对话本身就在模态栈里——对话一开，遮罩就盖在控制台上吃掉全部点击，表现为「选项点不动、只能按 Esc 关掉」。新增 `UTCUIManagerSubsystem::HasBlockingModal()`（把 `Dialogue` 排除），遮罩与面板渲染统一改用它；回归补两条断言锁死（对话打开时不得有"挡世界"模态、背包打开时必须算）。
  * **对话控制台重做为现代 CRPG 版式**（新 `STCDialogueConsoleWidget`，1340 宽贴底带）：左栏「说话人徽标 + 姓名 + 叙事正文 + 检定拆解」，右栏「回应列表」；回应行改 `SButton` + 自定义四态刷子（`TCUIStyle::GetRowButtonStyle()`），鼠标压上即高亮；锁定项保留在列内并内联原因（旧实现只标"锁定"不给理由）；无分支时把「继续 [Space]」放大成右栏主按钮；对话期间底部加 `HitTestInvisible` 暗压边（只画不挡，鼠标照旧落到选项与场景）。
  * **车卡真正数据化**：职业卡按 `GetAllClasses()` 的**条数**铺开（旧代码硬编码 3 张），六维在职业模板上做 4 点自由加点（8–18，实时显示剩余点数与模板差值），新增「名牌字」编辑，右侧实时预览「这套配置会得到什么动作快捷栏」（`AbilityIds` → 动作表，顺序即槽位顺序，未定义动作标红）——换职业立刻看到技能栏变化，确认时把 `AbilityScores / BadgeChar` 写进角色卡，与 CSV/资产同一条通道。
  * **第 10 槽热键缺陷**：`ATCPlayerController` 的 IMC 装配循环写成 `i < 9`，第 10 槽的 `0` 键从未映射（HUD 却照样显示 `[0]` 徽标），改为按 `HotkeyActions.Num()` 全量映射。
  * **验收**：编译 `Result: Succeeded`；回归 `Status=PASS` / `SuiteCount=11` / `FailureCount=0`（含新增 UI 模态断言）；`-TCDemoDialogue -TCHudShot` 与车卡面板 1600×900 截图核验通过。
* **2026-12-12 状态规则表与控制动作**：
  * 新增 `UTCStatusRuleCatalog` + `DT_StatusRules.csv`，19 个状态集中声明禁行动、禁移动、禁反应、借机威胁、攻击优劣势、近战自动重击、属性检定劣势与豁免自动失败/劣势；`UTCTurnManagerSubsystem`、`UTCCombatActionCatalog`、`UTCGameplayAbility_Attack`、AI 与 HUD 均改为读规则标志。
  * 动作表扩到 17 条：新增游荡者 `BlindingStrike`（命中后体质豁免，失败目盲 2 轮）与牧师 `HoldPerson`（感知豁免失败麻痹 2 轮，专注）；新增通用 `SavingThrowStatus` 执行族，`ThrownAoE / SavingThrowDamage / HitStatusSave / SavingThrowStatus` 共用 `ResolveSavingThrow` 与失败率预览。
  * 外观收口：模态遮罩淡入、面板轻缩放、Toast 淡入淡出、先攻当前单位呼吸描边、状态 pill 使用规则强调色；战况日志上移避让技能栏。新增 `VS_StatusRulesAndActions` 回归（19 状态 / 17 动作 / CSV 列对齐）。
  * **验收**：编译 `Result: Succeeded`；回归 `Status=PASS` / `14/14` / `FailureCount=0`；探针 `7/7`；`HUDCheck.png` 与 `SpellCheck_HoldPerson.png` 1600×900 实机核验通过。

### 5.6 版本控制与 Git LFS 规约（2026-12-03）

| 项 | 约定 |
|---|---|
| 主干 | 单主干 `master`；每个**可验证状态**一次提交，前缀 `feat:` / `fix:` / `docs:` / `chore:` / `assets:` |
| 忽略 | `.gitignore` 按 UE 标准：`Binaries/` `Build/` `DerivedDataCache/` `Intermediate/` `Saved/` `.vs/` `.vscode/` `.idea/` `*.sln` `*.suo` 等；另排除本机配置（`BuildConfiguration.xml`）、生成资产（`Content/Data/*.uasset`）、本地证据（`Regression_Summary.json` / `Probe_*.png` / `*.log`） |
| LFS | `.gitattributes` 对 `*.uasset` `*.umap` `*.upk` `*.udk` 及贴图/音频/模型/视频/设计稿启用 `filter=lfs diff=lfs merge=lfs -text`；文本（`*.cpp/*.h/*.cs/*.ini/*.md/*.py/*.sud`）强制 `eol=lf`，`*.bat/*.cmd/*.ps1` 强制 `eol=crlf`。**当前 764 个资产 / 469MB**（2026-12-14 清理 276 个未引用资源后，由 1040 个 / 951MB 降下来；YAML/`.glb`/`.afdesign`/`.ttf` 已补入 LFS 规则），主对象库 `3.6MB` |
| 必须入库 | 关卡依赖资产：`Content/Characters/Mixamo/**`（含 `_Source` master 动画与 `_Rigs` 重定向器，运行期不引用但管线必需）、`Content/Characters/Mannequins`（默认回退视觉）、`Content/Environment/CausalWorld`、`Content/StarterContent` **仅限关卡实际引用的材质/粒子/音效及其贴图**（模板地图 `StarterMap`/`Advanced_Lighting`/`Minimal_Default` 与 `HDRI_Epic_Courtyard` 等模板资源已清理，需要时从引擎模板重新添加）、`Content/Combat/Animations/Crouch`、`Content/Maps/*.umap`；否则仅凭代码检出无法复现关卡 |
| 禁止入库 | 引擎与插件二进制、`Intermediate/`、`Saved/`（含 `Saved/AnimPipeline/manifest_v2.json` 等管线中间产物，见 §5.6 备注）、`*.log`、`BuildConfiguration.xml`、`UE_ENGINE_ROOT`/`UE_SDKS_ROOT` 等本机环境变量 |
| 新克隆 | 必须 `git lfs install && git lfs pull`（或 `git lfs checkout`）把指针还原为实体；漏做会得到 131 字节的指针文件，关卡加载即报错。全量 pull ≈ 470MB，GitHub 免费带宽 1GB/月，建议按需 `--include` |
| 复核命令 | `git lfs ls-files | wc -l` = **764**（2026-12-14）；`git status` 干净；`git lfs fsck` 无 `unexpectedGitObject`；`Scripts/tools/audit_assets.py` 跑一遍，`Saved/Audit/unreachable_assets.txt` 不应出现「非管线源」的新条目 |

---

## 六、已落地工程结构（2026-12-03，设备B）

```text
TheChiBaCity/
├── TheChiBaCity.uproject          # 11 模块 + GameplayAbilities/EnhancedInput/SUDS/Python
├── Source/
│   ├── TCCore/                    # L0：值类型 / 8 个跨模块接口 / GameplayTags / 确定性随机 / 服务注册表
│   ├── TCWorld/                   # L1：世界账本 / 任务阶段机(TCQuestSubsystem) / 增量原子存档(3+3 存档位) / 场景装配
│   ├── TCRPG/                     # L1：AttributeSet / ASC / 5e 规则库 / 规则查询 / 角色注册
│   ├── TCGrid/                    # L1：150cm 多层网格 / 防穿墙吸格 / 高度 A* / LOS 掩体 / 困难地形区(TCDifficultTerrainZone)
│   ├── TCCombat/                  # L2：服务端回合机 / 沿格移动 / 遭遇 / 战术 AI / 战斗表现(TCCombatEffectActor)
│   ├── TCDialogue/                # L2：SUDS 桥 / 白红检定 / 被动内心旁白 / 检查表
│   ├── TCInteraction/             # L2：玩家控制器(EnhancedInput+ServerRPC) / 角色 / 多动词交互 / 探索移动 / 出口区(TCExitZone)
│   ├── TCUI/                      # L3：0-Tick Slate UI + TCUIStyle 设计系统（HUD & 8 个全屏面板：对话控制台/车卡/档案/背包/日志/搜刮/暂停存读档/单位观察/通关结算，共用 MakeScreenFrame 骨架）
│   ├── TCAutomation/              # L3：无头回归 Runner + 14 套件 + 视觉探针(含亮度门禁) + TC.RunRegression
│   ├── TheChiBaCity/              # 主壳：GameInstance(InitGlobalData) / AssetManager / GameMode
│   └── TheChiBaCityEditor/        # Editor：TC.EditorAudit（EntityId 唯一性巡检）
├── Config/                        # DefaultEngine/Game/Input/GameplayTags（含 TC_CombatLOS 通道）
├── Plugins/SUDS/                  # 外部源固定 commit 8b36640
├── .gitignore                     # UE 标准忽略（产物/本机配置/生成资产）
├── .gitattributes                 # LFS 追踪 uasset/umap 等二进制 + 文本 eol 规范
├── Run_Playable_Demo.bat          # 【入口】单人可玩切片（独立窗口，不打开编辑器）
├── Run_Visual_Probes.bat          # 【入口】7 机位视觉探针截图（含亮度门禁）
├── Run_Regression.bat             # 【入口】.sud Lint 前置 + 无头回归 + 摘要
├── Scripts/
│   ├── build.bat / run_headless.bat / run_tests.bat / bake_level.bat   # CRLF + 纯 ASCII 输出
│   ├── lint_suds.py               # .sud 对话脚本 Linter（E01–E11 / W01–W07，纯 Python 3，无 UE 依赖）
│   ├── Assets/
│   │   ├── prepare_mixamo_glb.py  # Mixamo GLB 预处理：烘焙 Armature 缩放/旋转、重算 IBM、身高归一化
│   │   ├── import_characters.py   # Saved/MixamoFixed -> /Game/Characters/Mixamo（先清旧资产）
│   │   ├── retarget_anims.py      # Manny 动画 -> 五角色骨架重定向，搬入 Anims/ 并清理根目录副本
│   │   └── import_causalworld.py  # CausalWorld 精选 GLB/glTF/HDR -> /Game/Environment/CausalWorld
│   └── Levels/
│       ├── bake_vs_dockyard.py    # 幂等关卡烘焙（6 层 Outliner / Z 贴合 / 确定性 EntityId / 对话接线 / 泥泞洼地）
│       ├── import_data_tables.py  # CSV -> DT_Skills(18) / DT_Backgrounds(6)
│       ├── import_dialogue.py     # .sud -> USUDSScript + StringTable + DT_Checks_VS
│       ├── audit_level.py         # Actor 分类 + EntityId 缺失
│       ├── audit_lights.py        # 光源 Mobility/强度/天光/后处理巡检
│       ├── audit_meshes.py        # 静态网格资产赋值巡检
│       ├── audit_party.py         # 小队/守卫 EntityId 与 AssignedPlayerIndex 巡检（只读）
│       ├── audit_scene.py         # 几何巡检：落地贴合 / 掩体分级 / 取景 / 穿插
│       └── capture_probes.py      # 编辑器视口截图（-game 截图不可用时的备选通道）
└── Content/
    ├── Maps/L_VS_DockyardGate.umap            # 垂直切片关卡（4 出生点 / 6 探针机位 / 9 实体 / 出口区 Exit_DockGate / 泥泞洼地）
    ├── Data/DT_Skills.csv, DT_Backgrounds.csv # 唯一权威源（.uasset 由脚本生成，不入库）
    ├── Dialogue/D_VS_GateGuard.sud            # 被动旁白 + 白/红检定剧本（唯一权威源）
    ├── Dialogue/*.uasset                      # 导入产物（.sud 为源，重导入可重建，已入库便于直接试玩）
    ├── Characters/Mannequins/                 # Manny/Quinn 骨骼网格 + Unarmed 动画（默认档案与资产回退，入库）
    ├── Characters/Mixamo/                     # 五名 Mixamo 角色：网格/材质/贴图/IK Rig/重定向动画（关卡依赖，入库）
    ├── Environment/CausalWorld/               # CausalWorld 中世纪环境：石墙/石板/栈道/箱桶/门/灯/旗帜（关卡依赖，入库）
    ├── Combat/Animations/Crouch/              # 潜行姿态：ABP_Crouch + 蹲伏待机/移动/起落过渡
    └── StarterContent/                        # 码头石板/砖墙/海面/建筑与照明素材（关卡依赖，入库）
```

### 6.0 单人试玩与视觉验证入口

| 脚本 | 用途 | 说明 |
|---|---|---|
| `Run_Playable_Demo.bat` | 单人可玩切片 | 编辑器未运行时会先增量编译，再以 `-game -windowed` 启动，**不打开编辑器** |
| `Run_Visual_Probes.bat` | 7 机位截图 | 遍历 `Probe_*` 机位输出 `Saved/Screenshots/L_VS_DockyardGate/` |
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
> `-TCDemoDialogue` 自动与 `NPC_DockGuard_01` 开对话并推进到检定结果；`-TCDemoDialogueVoice` 停在技能人格化内心旁白；`-TCDemoDialogueChoices` 停在主选项列表；`-TCDemoCombat` 自动触发 `Enc_VS_DockGate` 并演示悬停预测卡片；
> `-TCDemoInventory` / `-TCDemoCharSheet` / `-TCDemoPause` / `-TCDemoJournal` / `-TCDemoLoot` / `-TCDemoLevelComplete` 打开对应全屏面板；`-TCDemoCrouch` 自动进入潜行姿态；
> `-TCDemoInspect` 给守卫挂 `Prone` 并打开右键观察面板（抓 `InspectCheck.png`）；`-TCDemoProne` 只挂倒地并抓 `ProneCheck.png`；
> `-TCDemoImpact` 在主角前方引爆并抓 `ImpactHot/ImpactGone.png`（验证受击/爆炸特效会自行回收）；
> `-TCDemoFireBomb` 播一次「抛掷 → 落点爆炸」，分别抓 `FireBombFlight.png`（2.55s 飞行帧）、`FireBombCheck.png`（3.05s 爆炸帧）与 `FireBombGone.png`（6s 后无残留）；
> `-TCHudShotDelay=<秒>` 调整 `-TCHudShot` 的抓图时刻（默认 4s；对话「4 选项」帧约在 3.2s）；
> `-TCTurnDiag` 打印玩家回合的网格诊断（所在格 / 预算 / 可达格数 / 8 向邻格 `walkable·occupant·代价` / 不可走格的阻挡 Actor），默认关闭。
> 组合示例：`UnrealEditor.exe <uproject> -game -windowed -ResX=1600 -ResY=900 -TCHudShot -TCDemoCombat`。

### 6.0.1 手玩验收（M2 收口）

1. 跑 `Run_Playable_Demo.bat`，对照 [docs/M2_手玩检查单.md](docs/M2_手玩检查单.md) 逐项勾选（车卡 / 社交路线 / 战斗路线 / 面板走查）。
2. 退出后跑 `Scripts/collect_playtest_log.bat`：把 `Saved/Logs`、回归/探针摘要与探针图收进 `Saved/Playtest_<日期_时间>/`。
3. 把该目录与勾选结果一起回传；日志按「代码 / 内容 / 手感」三类归因。

### 6.1 已通过的门禁证据

| 门禁 | 命令 | 结果 |
|---|---|---|
| 全量编译 | `Scripts\build.bat` | `Result: Succeeded`，退出码 0 |
| 无头回归 | `Run_Regression.bat` (`-TCRunRegression`) | 前置 `.sud` Lint 通过后 `Regression_Summary.json` → `Status=PASS`，**14/14** 套件、`FailureCount=0`（含 `VS_RulesIntegrity`：优势生效 / 攻击骰含攻击者 / 奇袭按阵营 / 专注跨 ASC 清理 / 被拒提案不换骰 / 战后清状态 / 卸甲 AC 回落 / AoE 分层；`VS_SaveAndTurnIntegrity`：死亡存读档、双候选回退、防篡改、对话进度恢复、交互距离、撬锁需工具、放行开门、出口只结算一次、阵亡让出回合、存档位与检查点自动存档、任务对账幂等；`VS_ProgressionAndShortRest`：经验阈值 / 检定与任务完成阶段去重 / 短休回血回法术位（含控制器入口）/ 升级增益 / 成长分片往返；`VS_StatusRulesAndActions`：19 状态规则 / 17 动作 / 麻痹近战重击 / 震慑豁免自动失败 / 束缚敏捷劣势 / 目盲 GE 生命周期 / CSV 列对齐） |
| 对话脚本 Lint | `Scripts\lint_suds.py`（`Run_Regression.bat` 自动先跑） | `Content/Dialogue/D_VS_GateGuard.sud` → **0 错误 / 0 警告**；`--json` 供 CI、`--strict` 时警告也判失败 |
| 蓝图编译 | `-run=CompileAllBlueprints -unattended -nullrhi` | `0 errors, 0 warnings, 0 failed to load` |
| 单人可玩 | `Run_Playable_Demo.bat` | 独立窗口 1600×900 + BG3 风格 0-Tick Slate UI（先攻条 / 小队卡 / **资源片（移动·主·附赠·反应·一环）** / `[1-9/0]` 技能法术栏 / 实时命中率悬停卡 / 战况日志 / **1480 双栏贴底对话控制台（左叙事+检定拆带 / 右回应列表，行级悬停）** / **背包 `[I]` 三栏（装备槽 · 物品表 · 详情动作）** / **角色档案 `[K]` 三栏（身份+六维格+18 行技能表+技能书）** / 日志 `[J]` 三栏 / 暂停存读档 `[Esc]` 存档卡片 / 搜刮表格 / 单位观察 / 通关结算）+ 角色头顶动态血条铭牌 + **战斗表现（烈火瓶抛掷→粒子爆炸 / 命中火花 / 治疗光团 / 伤害跳字 / 命中顿帧与震屏）** |
| 战斗与 UI 实机核验 | `-TCHudShot -TCDemoCombat` / `-TCDemoInventory` / `-TCDemoCharSheet` / `-TCDemoPause` / `-TCDemoJournal` / `-TCDemoInspect` / `-TCDemoLoot` / `-TCDemoLevelComplete` | 悬停预测卡、5 个资源片 + 10 格技能栏、三栏背包/档案/日志、存档卡片、搜刮表格、观察面板、通关结算：**8 个全屏面板 + 战斗 HUD 全部 1600×900 截图核验**（`-TCHudShotDelay` 控抓图时刻） |
| 战斗视线与可走范围修复 | `-TCDemoCombat` 实跑 + 回归 | 攻击不再误判「全掩体」（反馈改为正常射程提示）；同一格位可达格 `18 → 36`，`RefreshDynamicObstacles` 变化数 `3 → 0`；回归 11/11 PASS |
| 战斗表现层（占位特效） | `-TCDemoFireBomb` | `FireBombFlight.png` 可见飞行中的橙色抛射物；`FireBombCheck.png` 可见落点处的粒子火焰并照亮地面；`FireBombGone.png`（6s 后）完全无残留；`-nullrhi` 回归不受影响（当时 9/9，现行基线 11/11） |
| 对话/背包交互截图（12-03 旧版式，**已被 12-06 双栏控制台取代**） | `-TCDemoDialogue -TCHudShot` / `-TCDemoInventory -TCHudShot` | 当时：历史 3 句 + 「d20(11) 加值 +4 DC12 =15 成功」拆解 + 3 选项；背包三栏 + 「将替换：精钢长剑」。现行版式见 §6.1 上方“战斗与 UI 实机核验”行与 `DialogueCheck.png` |
| 实机反馈修复（2026-12-05） | `-TCDemoInspect` / `-TCDemoProne` + 回归 | 观察面板显示生命 19/19·AC 14·六维·「倒地 · 近战受击有优势」·主手精钢长剑；两名守卫呈倒地姿态并弹出「倒地！」；回归 11/11 PASS；编译退出码 0 |
| 借机攻击（单格移动） | `Run_Regression.bat` | `VS_CombatHeightLOSAndOA` 新增断言通过：单格移动离开威胁格必须挂起断点，Resume 后不得二次前进路径索引 |
| 状态回合到期 | `-TCDemoCombat -TCDemoProne` + 日志 | AI 推倒调查员后，其回合结束打印 `[Pose] 起身` 与 `[ASC] 回合状态 Prone 到期移除（剩余标签=0）` |
| 特效强制回收 | `-TCDemoImpact` / `-TCDemoFireBomb` | `[VFXAudit] 特效触发 3.6s 后，场上残留粒子宿主：0`；`FireBombCheck`（火焰）→ `FireBombGone`（6s 后无残留） |
| 头顶血条跟随治疗 | 代码路径 | `Health/TempHealth/MaxHealth` 属性变化即刷新铭牌（伤害、治疗、复活同一入口） |
| 网格审计 | `-TCGridAudit` + `Saved/GridAudit.csv` | 200 格 / 192 可走 / 8 不可走（1 掩体=1 格）/ 四阶楼梯各 2 格 / 无道具顶面格；修正前 28 格不可走、楼梯仅 2 个踏面、出口自挡 2 格 |
| 视觉探针 | `Run_Visual_Probes.bat` | 退出码 0，7 张图 `Probe_01~07.png` 落盘 `Saved/Screenshots/L_VS_DockyardGate/`；亮度门禁 `Probe_Summary.json` → `Status=PASS`、`ShotCount=7`、`FailureCount=0`，均值 **97.7~123.2**（黄昏调色后；区间 `[12,210]`；12-06 未调色时为 154~191）；`Probe_07_ExitGate` 正面平视门面，覆盖门扇/双侧门柱/门后围栏与出口空地 |
| 角色动画 | `-game ... -TCDemoAnim=<Slot>` + 日志 `[Anim] <Entity> -> <Slot>` | 5×32=160 个 `<Key>_TC_<Slot>`；Hips 高度 待机 ~99cm / 重击 73~80cm / 死亡 82~87cm；`Melee1/CombatIdle/Throw/DeathF/Crouch` 截图核验；探索/战斗/潜行状态切换日志正确 |
| 角色全量换装（2026-12-06） | `prepare_mixamo_glb.py` → `import_characters.py` → `retarget_anims.py` + 回归/探针 | 烘焙 GLB 根 `Armature` 的 0.01 缩放后，五人网格身高 **170~195cm**、脚底 `foot_z≈0`；重定向 **5×37** 资产、5 套 ABP 校验通过；无头回归 **11/11**、视觉探针 **7/7**（无粉色面片/退化骨骼）；`Scale3D is (nearly) zero` 与 `skinned mesh is not root` 警告归零 |
| 环境全量换装（2026-12-06） | `import_causalworld.py` → `bake_vs_dockyard.py` + 回归/探针 | 34 个 CausalWorld GLB/glTF 入库（石墙/石板/栈道/箱桶/矮墙/门/吊灯/桌椅/红蓝旗帜/枯树）；掩体保留碰撞代理盒、视觉换 CausalWorld 网格；探针 **7/7** PASS（黄昏调色均值 120~170），回归 **11/11**，网格 200 格 / 困难 9 / 实体 9 / 出生点 4 / 探针 7 与换装前一致 |
| 困难地形（2026-12-06） | `bake_vs_dockyard.py` + 回归 | 关卡烘焙 **200** 格不变、困难地形 **9 格**；`VS_NavMeshToGridAntiWallSnap` 新增断言：进入困难格代价 `10 → 20`、15 单位预算够不到、20 单位刚好够；`VS_LevelBakeAndGridCoverage` 新增"困难格 ≥ 6"接线断言 |
| 对话可点击 / UI 模态（2026-12-06） | `Run_Regression.bat`（`VS_CombatActionsEquipmentAndUI`） | `HasBlockingModal()`：对话打开时必须为 **false**（整屏 scrim 不再盖住选项、点击不再被吃掉），背包/角色表等全屏面板打开时必须为 **true**，`CloseAllModals()` 后必须回到 false |
| 车卡数据化（2026-12-06） | `-TCHudShot` 1600×900 截图 + 数据通道 | 职业卡条数来自 `GetAllClasses()`（内置 < `DT_Classes.csv` < `DA_ClassRoster`）；六维 4 点加点写入 `bOverrideAbilityScores/AbilityScores`；右侧预览的槽位顺序与 `AbilityIds` 一致，未定义动作标红（改表即改栏） |
| 中毒可玩来源（2026-12-06） | 回归 + 实机 | 调查员动作表含 `PoisonBomb`（需 `Bomb_PoisonVial`），投掷后扣 1 瓶 + 主行动；出射程被拒且不推进骰面序号；中毒 2 轮由回合效果表到期摘除 |
| 小队成长与休整（2026-12-10） | `Run_Regression.bat` + `-TCHudShot` | 小队共享经验（击杀/检定/任务完成阶段/通关）、Lv1–5 固定增益、短休 2/2 次 + 长休全恢复；HUD 小队卡显示 `Lv.N · XP a/b`，右上菜单条显示 `短休 N/2 [G]` 与 `长休 [H]`；任务阶段奖励按「刚完成的阶段」发放，完成/重置事件去重；控制器短休/长休 RPC 入口纳入回归 |
| 对话身份与检定信息（2026-12-10） | `-TCDemoDialogue -TCHudShot` | 说话人徽标按 NPC 身份显示（守卫=「卫」，不再误用玩家职业徽标）；检定横带显示具体技能（如「游说 检定」）+ 加值 / DC / 结果 / 构成 |
| 技能人格化对话（2026-12-10） | `-TCDemoDialogueVoice` / `-TCDemoDialogue` | 内心旁白切换为「读心」「余光」等技能人格，使用各自人格色并显示被动值/DC；历史保留声线标签；回应卡首行标出声线、技能、白/红检定、DC 与成功率，正文独立成行；检定结果卡显示「分寸/压迫感」等声线裁决语 |
| 心智内阁（2026-12-10） | `-TCDemoDialogueVoice` / `-TCDemoDialogue` | 对话顶栏新增 18 技能人格被动值窄带，按被动降序展示 6 条；当前内心旁白 / 最近检定声线以人格色深底高亮，正文与选项区不被挤压 |
| 对话历史与选项停点（2026-12-10） | `-TCDemoDialogueChoices` / `-TCDemoDialogue` | 历史区固定最高 186px、可滚轮回看并在视图重建后自动滚底；`-TCDemoDialogueChoices` 停在 4 项主回应列表，便于核验选项信息层次；`DialogueResult` 态仍保留完整前文与检定拆解 |
| 倒地补刀（2026-12-10） | `Run_Regression.bat` + `combat_ai_baseline.png` | 仅当没有清醒目标处于近战触及内、且倒地队员已累计 2 次死亡豁免失败时，相邻近战 AI 消耗主行动补刀；`VS_DownedAndDeathSaves` 直接覆盖服务端门槛：远程拒绝、非相邻拒绝、0 主行动拒绝，以及相邻处决后失败计数 2→3 与主行动清零；战况日志显示「终结一击」 |
| 历史基准门禁 | `Scripts\bake_level.bat` / `audit_scene.py` / `SUDSTest` | `L_VS_DockyardGate` 关卡烘焙（当时 225 格；2026-12-03 重烘焙实测 **200** 格，以运行日志 `[Grid] 烘焙单元 N 个` 为准 / 8 实体 / 4 出生点 / 6 探针机位）、几何巡检 15 项 0 问题、SUDS 导入校验已在先前基线验证通过（见 `§7`） |

### 6.2 已知限制（当前版本）

1. **角色与动画**：已全量换装 Mixamo 五人（Vanguard / Akai / Medea / Big Vegas / Ty），**动画已从"UE Manny 重定向副本"替换为 32 段原生 Mixamo 动作**（160 个 AnimSequence，管线见 [docs/07](docs/07_角色动画体系.md)）；仍缺按武器区分的动作树（长剑/匕首/钉头锤共用单手套）、弩手专用弩射击（暂用弓动作）、盾牌网格、专用饮药/受击方向；原生 2317 条 FBX 无法直导，需继续走"挑段 → GLB 合并 → 重定向"；阵营区分色（玩家蓝 / 守卫红）在 Mixamo 角色上暂时丢失，仅靠模型区分。
2. **联机未验证**：代码路径已按 Listen Server 权威与 `AssignedPlayerIndex` 归属校验实现（单人 `NM_Standalone` 允许 P0 代控小队队友），未做 2 人 PIE 冒烟。
3. **批处理脚本必须纯 ASCII**：`cmd` 按 OEM 码页解析 `.bat`，UTF-8/GBK 中文会被拆断并误判为重定向；`Scripts/*.bat` 已统一为纯 ASCII 英文输出；根目录交互入口 `Run_*.bat` 保留中文提示时固定 `chcp 65001` + UTF-8，两者**不得在同一文件混用代码页**。
4. **先攻条与小队卡数值已同源（2026-12-03 复核关闭）**：两处均读同一个 `FTCCombatUnitHUDInfo`（`TCHUDOverlayWidget.cpp` 中 `Unit.Health` / `Unit.ArmorClass`），且 `RefreshFromSubsystem` 一次性重建全部容器，不存在两套缓存；`-TCDemoCombat` 截图实测先攻条与小队卡均为 `22/22 AC14`、`20/20 AC16`，原 🟡 待修项关闭。
5. **本机 UBT 会把编译/链接失败报成 `Exited with error code 5`（2026-12-05 补充根因）**：除"并发过高导致子进程创建失败"之外，**更常见的是某模块 `Intermediate` 下的 `.rsp/.obj/.lib` 状态陈旧**——表现为失败总是集中在同几个目标、且手动 `cl.exe @"...rsp"` 能过。判别与处置：
   * 手动复现：`cd %UE_ENGINE_ROOT%\Engine\Source` 后执行 `<MSVC>\Hostx64\x64\cl.exe @"<ProjectRoot>\Intermediate\...\<Module>\<File>.cpp.obj.rsp"`，能过即非代码问题；
   * **先清该模块产物**：删 `Intermediate/Build/Win64/x64/UnrealEditor/Development/<Module>`（必要时连 `Binaries/Win64/UnrealEditor-<Module>.*`），重建即 0 错误（2026-12-05 分别在 TCUI / TCRPG+TCInteraction / TCCombat / TheChiBaCity / TCAutomation 复现并用此法解决）；
   * 并发仍不稳时把 `BuildConfiguration.xml` 的 `MaxParallelActions` 降到 `2`（本机现值；原文件备份 `.bak_parallel`）。
   * **2026-12-06 复现补充**：真实的**源码语法错误**（多一个右括号）同样只报 `code 5`、不带任何编译器输出，容易误判为环境问题——先手动跑一次 `cl.exe @"...rsp"` 看真实诊断，再决定是改代码还是清产物；若手工编/链过的 `.obj/.lib` 与 `Intermediate` 记录不一致，同样会以 `code 5` 反复失败，清掉该模块产物后由 UBT 重新产出即可。
7. **出口区探针取景仍需人工判读**：`Probe_07_ExitGate` 已补上（正面平视门面，覆盖门扇/门柱/围栏/门后空地），但白盒阶段门扇是锈色金属板、与木围栏同色系，判读需结合 `Probe_Summary.json` 的亮度与人工审图，不能只靠自动门禁。
6. **外部资源库导入进度**：Mixamo 角色与 CausalWorld 中世纪环境已入库并用于实机（见 §6.1）；CausalWorld 的 HDRI 已入库但尚未接 SkyLight；Kenney FBX（`Town_Fortifications` / `Town_Market_Buildings`）因 UE 5.6 Interchange FBX commandlet 管线卡死暂未导入；Cyberpunk CRPG 库尚未导入。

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

| 2026-12-03 | **实机 P0 修复（战斗视线 / 可走范围）+ 环境与构建**：① `QueryVisionAndCover` 采样射线命中目标自身胶囊导致攻击恒判「全掩体」，改为角色胶囊忽略 `ECC_TC_CombatLOS`；② `IsCellBlockedByObstacle` 用 `ECC_WorldStatic` 通道查询，把 `BeginPlay` 时刻站在场上的小队角色烘成障碍，可走范围退化为 1 格宽走廊，改为按对象类型（`WorldStatic`/`WorldDynamic`）查询；③ 新增 `-TCTurnDiag` 网格诊断开关；④ 补齐 `DT_Skills`/`DT_Backgrounds` 生成资产；⑤ 环境实测纠错：`E:` 为机械盘（原「两块 NVMe」结论作废）、工程迁至 `E:\llmUsage\TheChiBaCity`、引擎回到 `D:` 布局、`Intermediate` Junction 至 `D:`、UBT 并发 `2→8` / `MemoryPerActionBytes=0` | 全部 |
| 2026-12-03 | **全量一致性校准 + 仓库整理**：同步 HUD 重构 / 蹲伏姿态 / 战斗反馈 / 吸格修复的当前实现；`TCCore` 接口数 7→8（新增 `ITCCombatFeedbackSink`）并在 `02` 补齐契约；`03` 补「流程 C 操作拒绝与反馈」与吸格扫掠红线；`04/05/06` 同步资产入库与门禁项；README 新增 §5.6 版本控制与 Git LFS 规约、§6.0 联调截图入口、§6.1 三条视觉证据行；`.gitignore` 按 UE 标准重写、`.gitattributes` 启用 Git LFS | 全部 |
| 2026-12-03 | **表现层与交互增补**：① 新增 `TCCombatEffectActor`/`TCCombatVFX`（抛掷→落点爆炸、命中火花、治疗光团、`bReplicates` 本地重放），`FireBomb` 走真实抛掷表现；② 对话控制台加宽 + 历史滚动 + 检定拆解横幅 + 全部选项 + `Server_EndDialogue` 离开入口；③ 背包加已装备标记 / 负重条 / 替换对比 / 页脚提示；④ 战斗骰子改为回合内动作序号派生（去掉墙钟时间）；⑤ 回归格数口径改为 `GetBakedCellCount()`（225→200 纠正）；⑥ `FTCRollResult` 增加 `AppliedAdvMode`；⑦ 修复 `docs/05` Gate0 过期环境条目与 `chcp` 口径，`BuildConfiguration` 并发 `8→4` | README/02/03/05 |
| 2026-12-03 | **战斗系统与全套 UI 重构**：① 补齐 GAS `UTCDamageExecution` / `UTCGE_Damage_Instant` / `UTCGE_Healing_Instant` 与 `TempHealth` 吸收，状态 GE 全量迁至 `UTargetTagsGameplayEffectComponent`（消除 C4996）；② 新增 `UTCCombatActionCatalog`（13 个动作法术；现为 17 条定义 / 16 条玩家动作 + AI 处决）、`UTCItemCatalog`（14 件装备消耗品与 AC 重算），完善 5e 优势/劣势抵消、高地/掩体/`Bless`/`Burning` 结算及 AI 战术节奏；③ 修复 `FTCCellCoord::IsValid()` 将 `X=-1`/`Y=-1` 中心行列误判为无效的 Bug 与 LOS 足底偏高 Bug；④ 前台接入鼠标悬停命中率/掩体/借机威胁/路径折线/AoE 实时预测与世界 `UWidgetComponent` 头顶血条铭牌；⑤ UI 重构拆分为 `STCInventoryPanel`、`STCCharacterSheetPanel`、`STCQuestJournalPanel`、`STCLootPanel`、`STCPauseMenuPanel`、`STCHUDOverlayWidget` 与 `TCUIStyle`；新增 `VS_CombatActionsEquipmentAndUI` 套件，9/9 PASS（当时口径，现行 14/14）、`CompileAllBlueprints` 0 错误、`Run_Visual_Probes` 与 1600×900 HUD/背包/角色表截图全部核验通过 | README/02/03/05/06 |
| 2026-12-04 | **战斗表现层重做 + 规则层五项**：表现层从"球体缩放"改为 StarterContent 真实粒子与音效（`PlayMeleeImpact/PlayMiss/PlayHeal/PlayExplosion/PlayRangedBolt`），新增 `ATCFloatingCombatText` 跳字、0.16s 命中帧延迟、局部顿帧、镜头跟随与震屏；规则层补移动可打断（退预算/落格心）、借机决策交玩家（`OnReactionPrompt`）、威胁格常驻、换装每回合 1 次 + 归属校验、守卫探索期转身喝止 | README/01/02/03/05/06 |
| 2026-12-05 | **实机反馈 13 项闭环**：① 远程不再自动接近（仅近战动作走近）；② 动画统一 `IgnoreRootMotion` + 战斗待机格心锚定；③ L0 `UTCInputGateSubsystem` 输入闸门 + HUD 模态遮罩（修 UI 穿透）；④ 右键单位观察面板（`STCUnitInspectPanel`，状态含剩余轮数）；⑤ 粒子强制回收（宿主 LifeSpan + 定时器销毁，弩矢不再走爆炸）；⑥ 倒地姿态与「倒地！」跳字，`OnTargetTurnEnd` 相位补发 + 标签兜底清除 + `AdvanceTurn` 重入锁；⑦ 战况日志记录具体动作（`WorldEvent.CombatAction`）；⑧ 敌我角色种子表（`FTCCharacterSeed`）统一档案/装备/物资；⑨ 头顶血条订阅属性变化；⑩ 借机单格移动修复 + 回归断言；⑪ 战术覆盖层描边；⑫ 观察面板文案瘦身；⑬ 文档全量同步 | 全部 |
| 2026-12-06 | **审计 18 项缺陷闭环 + 系统补齐**：规则层（优势/攻击骰含攻击者/专注跨 ASC/卸甲 AC/三处种子归口）、回合机（被拒提案不推进序号、奇袭按阵营、阵亡让出回合、重入锁、AoE 分层）、存档（双候选回退/防篡改/死亡标签驱动/对话恢复/战斗禁存档）、存档位 3+3 与检查点自动存档、交互距离与撬锁工具、潜行重构与 RPC 归属校验、社交放行开门、出口区与通关结算、任务阶段机双轨推进、两个新回归套件（9→11）、探针亮度门禁、`.sud` Linter、回归存档隔离；并补 **困难地形**（代价 ×2 + `TCDifficultTerrainZone` + 泥泞洼地 9 格）与 **毒瓶**（`PoisonBomb`，中毒状态首次具备玩法来源），清理 `TCGE_Cover_*` / `UTCPassiveDirector` / `bAllowFall` / `OpportunityAttackCells` 死代码。验收：编译 Succeeded、回归 11/11、Lint 0/0、探针 6/6、烘焙 200 格 | 全部 |
| 2026-12-06 | **对话系统重做 + 车卡数据化**：修复"对话选项点不动"（整屏 scrim 把对话也当挡世界模态，新增 `HasBlockingModal()` 并补回归断言）；新 `STCDialogueConsoleWidget` 双栏控制台（左叙事+检定拆解、右回应列表，行级悬停刷子、锁定项内联原因、无分支时放大「继续」、对话期底部只画不挡的暗压边）；车卡按数据条数铺职业卡 + 4 点六维加点 + 名牌字 + 动作快捷栏实时预览；修第 10 槽 `0` 键未映射。验收：编译 Succeeded、回归 11/11、两张 1600×900 截图核验 | README/05 |
| 2026-12-06 | **全界面视觉统一改版**：`TCUIStyle` 重写（统一字号入口 / 分区标题 / 键位块 / 主次按钮四态刷子 / 四角角标），`MakePanel`/`MakeHeaderBar`/`MakePill`/`MakeHPBar`/`MakeActionCard` 全量按新规范重做 → 所有面板自动继承；对话控制台二次重做（1480 宽双栏、20pt 台词、44px 选项行、检定横带、金色主按钮、去掉写死场景副标题）；车卡改三栏（职业列表 / 六维加点 / 技能栏预览 + 概览）；HUD 技能栏方块化、小队卡加框、日志加分隔；新增 `-TCHudShotDelay`。验收：编译 Succeeded、回归 11/11、5 张 1600×900 截图核验 | README/05 |
| 2026-12-06 | **全屏面板结构统一**：`MakeScreenFrame` / `MakeColumn` / `MakeTableHeader`+`MakeTableRow` / `MakeStatTile` 进 `TCUIStyle`；角色档案改三栏（身份+数值格+技能表18行+战斗技能书）、背包改三栏（装备槽+物品表+详情动作）、暂停改存档卡片+速查、日志改当前目标+三栏记录；新增 `-TCDemoPause` / `-TCDemoJournal`。验收：编译 Succeeded、回归 11/11、4 张 1600×900 截图核验 | README/05 |
| 2026-12-06 | **剩余三面板结构化**：搜刮改表格式（行内拿取 + 页脚全部拿取）、单位观察改「数值格+状态 / 能力·装备·物资」、通关结算改「路线分支 / 统计表」；新增 `-TCDemoLoot`。验收：编译 Succeeded、回归 11/11、2 张截图核验；通关结算待手玩流程核验 | README |
| 2026-12-10 | **小队成长 / 休整 / 对话身份修正**：新增 `UTCProgressionSubsystem`（共享经验、Lv1–5 增益、短休 2 次 + 长休重置、存档分片）、`VS_ProgressionAndShortRest` 回归（12/12）、HUD 等级/经验与 `[G]` 短休 / `[H]` 长休入口、任务阶段奖励改为按「刚完成的阶段」发放并附 `PayloadDetail` 去重；对话控制台说话人徽标改按 NPC 身份显示，检定横带显示具体技能名。验收：编译 Succeeded、回归 12/12、探索 HUD 与对话控制台 1600×900 截图核验 | README/03/M2 |
| 2026-12-10 | **倒地濒死 / 死亡豁免 + 敌方 AI 消耗品**：小队成员 HP 归零转昏迷可被治疗救起，回合开始掷死亡豁免（自然20苏醒 / 3成功稳定 / 3失败阵亡，胜利后自动起身）；HUD/铭牌显示「濒死」与豁免进度；敌方 AI 残血自愈、聚团投掷炸弹、集火，消耗品统一从各自容器扣减；新增 `VS_DownedAndDeathSaves` 回归。验收：编译 Succeeded、回归 13/13、`-TCDemoDowned` 1600×900 濒死截图核验 | README/M2 |
| 2026-12-10 | **极乐迪斯科式技能人格对话**：`FTCDialogueLine` / `FTCDialogueClientView` / `FTCDialogueChoiceVM` 增加声线名、技能标签、被动值、检定类型与人格色；SUDS 的 `Insight/Perception` 旁白分别呈现为「读心/余光」，回应卡首行显示「分寸/压迫感 + 游说/威吓 + 白/红检定 + DC + 成功率」，检定结果卡以声线口吻反馈；剧本新增第二条被动旁白并重导入资产。验收：编译 Succeeded、回归 13/13、`-TCDemoDialogueVoice` 与 `-TCDemoDialogue` 1600×900 截图核验 | README/TCDialogue/TCUI/M2 |
| 2026-12-10 | **对话历史滚动 + 定向补刀**：对话历史区改为固定高度 `SScrollBox` 并在视图重建后自动滚底，新增 `-TCDemoDialogueChoices` 实机停点与「细节癖 / 分寸」两条被动旁白；`ITCCombatant` 增加死亡豁免读取与 `ApplyFinishingBlow`，仅允许相邻近战 AI 在无清醒目标可打且倒地队员已 2 败时补刀；`VS_DownedAndDeathSaves` 增加服务端门槛直接回归（远程、距离、行动点、相邻处决）。验收：编译 Succeeded、回归 13/13、`dialogue_choices_history.png` / `dialogue_result_history.png` / `combat_ai_baseline.png` 1600×900 核验 | README/TCCore/TCInteraction/TCCombat/TCUI/M2 |
| 2026-12-10 | **心智内阁**：`FTCDialogueVoiceVM` 汇总 18 项技能人格的修正值 / 被动值 / 人格色并按被动降序送入对话视图；控制台顶栏新增窄带卡片，当前旁白或最近检定声线以深色人格底高亮。回归 `VS_DialogueWhiteLockAndUnlock` 增加 18 条声线、排序与激活态断言；1600×900 截图核验主动旁白与检定结果两种状态 | README/M2 |
| 2026-12-06 | **M2 手玩验收配套**：`docs/M2_手玩检查单.md`（准备/车卡/社交路线/战斗路线/面板走查/日志回收，含判废条件）+ `Scripts/collect_playtest_log.bat`（一键收 Logs/摘要/探针图，规避 WMIC 黑名单与码页问题）+ `-TCDemoLevelComplete` 布局核验入口 | README/05 |
| 2026-12-06 | **HUD 资源条规格化**：回合经济改 5 个同规格资源片（移动/主/附赠/反应/一环，左语义条+标签+数值），与操作按钮之间加竖分隔；补 HUD 的 `LOCTEXT_NAMESPACE`。验收：编译 Succeeded、回归 11/11、战斗 HUD 截图核验 | README |
| 2026-12-07 | **动画全量替换（Mixamo 32 段 × 5 角色）**：新增 `Scripts/Assets/anim_pipeline/`（FBX→单 GLB→导入→IK 重定向），产出 160 个 `<Key>_TC_<Slot>`；`ATCCharacterBase` 加 0.1s 移动状态机（四向走/跑/潜行/战斗持械/弩手瞄准）、回合机 `OnCombatActionPerformed` 动作映射、受击分级/死亡定格/起身、低模武器挂件；新增 `-TCDemoAnim` 近景核验入口与 `docs/07`。验收：编译 Succeeded、回归 11/11、探针 7/7、Hips 高度与动作截图核验 | README/02/03/05/06/07 |
| 2026-12-07 | **动画管线踩坑固化**：纯骨骼 FBX 无法直导；Y Bot 载体必须删重复骨架（否则轨道带哈希不绑定）；root scale 0.01；清 `RetargetSourceAsset` 才能保存；IK Rig 必须重建绑定否则 `IKRetargetProcessor:1614` 断言；单角色重定向约 4~5 分钟，建议分 5 次跑 | docs/07 |
| 2026-12-11 | **战斗动作全量数据化 + HUD 读表**：新增 `Content/Data/DT_CombatActions.csv`（45 列 / 15 条定义 = 14 条玩家动作 + AI 处决），`UTCCombatActionCatalog` 以 `ExecutionKind` 统一提交/结算/悬停预览，删除 `Attack` 能力、动画与 AI 选招里的 `AbilityId` if 链；烈火瓶/毒瓶合并为 `ThrownAoE`，命中后状态改读 `HitStatus*`；HUD 技能槽使用 `IconBadge + AccentColor` + 槽位号角标，选中槽呼吸描边、悬停预览拆成主判定与修正两行，`bIgnoreCover` 动作显示「无视掩体」，车卡/角色档案同步动作徽标。战斗 VFX 统一按 `VfxStyle × Cast/Hit/Miss/Heal` 分发（圣火/治疗/祝福/推撞/投掷物），`GasAttack` 以 `PayloadDetail` 回传 AbilityId；状态显示名与描述集中到动作目录。验收：编译 Succeeded、回归 13/13、探针 7/7、1600×900 战斗 HUD / 无视掩体预览 / 车卡 / 角色档案截图核验 | README/02/03/06/07 |
| 2026-12-12 | **状态规则表 + 控制动作 + 外观收口**：新增 `DT_StatusRules.csv`（19 状态 / 22 列）与 `UTCStatusRuleCatalog`，把禁行动/禁移动/禁反应、攻击优劣势、近战自动重击、属性检定劣势、力量/敏捷豁免自动失败与敏捷豁免劣势集中到数据表；回合机、攻击求解、AI 与 HUD 统一读规则标志。新增 `BlindingStrike`（体质豁免失败目盲 2 轮）与 `HoldPerson`（感知豁免失败麻痹 2 轮，专注），动作表扩到 17 条（16 玩家 + AI 处决），新增通用 `SavingThrowStatus` 执行族并统一 `ResolveSavingThrow` 口径。表现层新增模态/Toast 淡入、面板轻缩放、先攻呼吸描边与规则强调色状态 pill，战况日志上移避让技能栏。新增 `VS_StatusRulesAndActions` 回归。验收：编译 Succeeded、回归 14/14、探针 7/7、`HUDCheck.png` / `SpellCheck_HoldPerson.png` 1600×900 核验 | README/02/03/05/06/07/M2 |

### 7.1 文档一致性自检（每次改动后执行）
1. 状态词只剩三种：`✅ 已交付` / `🟡 部分完成` / `⏳ 规划项`；禁止再出现"规划态（待实现）"这类全局措辞。
2. 模块数量、回归套件数、Actor 数、亮度区间等**数字只在 README §5.5 / §6.1 定义一次**，其余文档引用不重复写死。
3. 文档提到的类/命令必须能在 `Source/` 或 `Scripts/` 里 grep 到；查不到的一律标 `⏳ 规划项`。
4. 每次验收跑完，先更新 `README §6.1` 证据表，再改 `docs/06` 勾选项，最后改 `docs/05` Gate 清单，避免三处口径打架。
