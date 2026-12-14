# 06 里程碑 Roadmap 与 Agent 分发规约

> **状态**：`执行中（M0 已交付；M1 骨架与数据资产已落地、仅待联机冒烟；M2 仅待 —game 5 分钟手玩复核（检查单与证据回收脚本已交付）；M3 核心战斗 / 状态规则表 / 粒子化表现层 / 模块化 UI / 单位观察已落地，单人优先）`（2026-12-12） | **上游总览**：[01_总体架构与技术决策.md](01_总体架构与技术决策.md) | **工程红线**：[05_工程规范与避坑检查清单.md](05_工程规范与避坑检查清单.md)

---

## 1. 里程碑总览（先垂直切片，再横向铺系统）

```text
[M0: 环境 / SUDS组装 / GAS就绪] ──▶ [M1: 契约冻结 / 联机与双态底座] ──▶ [M2: 垂直切片: 码头警岗全闭环]
                                                                                  │
   ┌──────────────────────────────────────────────────────────────────────────────┘
   ▼
[M3: 横向 I - 5e全职业/法术/状态] ──▶ [M4: 横向 II - 跑团自由度/任务/门禁经济] ──▶ [M5: 横向 III - 多层网格/AI/封板]
```

---

## 2. 分阶段里程碑与可验证验收标准

### M0：环境就绪、SUDS 组装与 GAS 底座初始化（对齐 Gate 0）— ✅ 2026-12-02 设备B 已交付
> 双端差异与隔离规则见 [README.md §五](../README.md#五双设备环境与隔离规约2026-12-02)。下列任务中，环境配置由各端按设备私有值执行，插件以外部固定版本为锚点（注：后续已完成 `git init` 并启用 Git LFS）。

* **核心任务**：
  1. 两端各自配置本地 `UE_ENGINE_ROOT`（A: `D:\UnrealEngine\UE_5.6`；B: 未设置，脚本回退命中 `D:\UnrealEngine\UE_5.6`，见 [README §5.3](../README.md#53-设备b当前设备2026-12-03-复测)），调优 `BuildConfiguration.xml`（`bAllowUBAExecutor=false`、`MemoryPerActionBytes=0`、`MaxParallelActions` 按**核数 × 内存**取小值：本机 12 核 / 16GB 取 **4**，取 8 会触发子进程创建失败并伪装成 `code 5`）；`Intermediate` 用目录联接放到 NVMe（本机 `E:` 为机械盘）；B端另确认工具链（由本机 VS2022 `D:\Program Files\Microsoft Visual Studio\2022` 提供）可被 UBT 识别。
  2. 两端按登记的 URL + Commit/Tag 从外部源（GitHub 等）获取同一版本 SUDS，各自组装至 `Plugins/SUDS/`（B端无 `E:\llmUsage`，禁止引用A端路径）；`.uproject` 启用 `GameplayAbilities`、`EnhancedInput`、`SUDS`。
  3. 搭建 `Scripts/*.bat`（CRLF + 纯 ASCII 输出 + `chcp 936`，只读 `UE_ENGINE_ROOT` 并支持 `D:`→`F:` 探测）与 `TCCore` 空壳 + `UTCAssetManager`（`InitGlobalData()`）。
* **可验证验收标准（设备B 实测证据）**：
  - [x] `Scripts/build.bat` 全量编译退出码 `0`（`Result: Succeeded`，114 actions / 61s；增量 4~16s）。
  - [x] `-game -nullrhi -unattended -nosplash` 启动空白图退出码 `0`，日志 `Game class is 'TCGameMode'`、9 个子系统初始化完成。
  - [x] `TC.RunRegression` 输出 `Saved/TheChiBaCity/Regression_Summary.json` → `Status=PASS`（M0 当时 3/3 套件；现行套件数以 [README §6.1](../README.md#61-已通过的门禁证据) 为准）。
  - [x] 原生 `-ExecCmds="Automation RunTests SUDSTest; Quit"` 全部 PASS（46/46，0 失败）。

### M1：契约冻结、服务端 GAS 骨架与双态空间底座（对齐 Gate 1）— 🟡 骨架与数据资产均已落地，仅待联机冒烟
* **并行任务分配**：
  * **架构锁定**：`TCCore` 冻结 [02](02_模块接口与数据契约.md) 全部结构、8 个跨模块接口（含 `ITCCombatant` / `ITCCombatFeedbackSink`）及 `FTCGameplayTags`。
  * **Agent-RPG**：`UTCAttributeSet`（复制+钳位）、`UTCAbilitySystemComponent`（`Mixed`/`Minimal` 分级）、`UTCDnDRuleLibrary`（确定性 `CityHash64` 掷骰与优势抵消）。
  * **Agent-Grid**：`ATCGridVolume`、`UTCGridSubsystem`（`150cm` 稀疏多层 + **`AllocateCombatSnapCells` 防穿墙吸格**）与高度 A*。
  * **Agent-World**：`UTCWorldLedgerSubsystem`、`UTCSaveSubsystem`（Delta Save + `.tmp/.bak` + Checksum + `TryGet*`）、`UTCSceneSetupSubsystem`（Find-Or-Spawn + 唯一 ID 断言）。
  * **Agent-Dialogue / Combat / Interaction / UI**：SUDS 服务端桥接、`UTCTurnManagerSubsystem`（Server 权威 `NavMesh↔Grid` 状态机+回合 GE 计数器）、`NavMesh` 跟随槽位、单一模态栈。
* **可验证验收标准**：
  - [x] `m1_baseline` 无头回归 `Regression_Summary.json` `Status == "PASS"`，0 `Handled ensure`（`VS_RuleMath` / `VS_NavMeshToGridAntiWallSnap` / `VS_CorpseLootAndDeltaSave`）。
  - [x] **存档正/反测试 PASS**：往返一致、`SaveSeed` 字符串存取无精度丢失、篡改 Checksum 被拒绝；`.tmp/.bak` 原子写已实现（截断文件回退 `.bak` 用例待补）。
  - [x] **吸格与联机基线测试 PASS（单机部分）**：3 人同点互斥吸格、跨层 `ΔZ>120cm` 不误吸、不可通行目标拒绝寻路全部 PASS。
  - [ ] ListenServer + 1 Client PIE 联机冒烟 —— **按当前优先级暂缓（先保单人可玩）**；`.umap` 与 Pawn 已就位，随时可补。

### M2：核心垂直切片 — “码头警岗：自由探索 × DE 对话 × 立体方格战”（对齐 Gate 2）— 🟡 单人闭环与 `ExecCalc` 已落地，仅待独立 `-game` 5 分钟实机手玩（[检查单](M2_手玩检查单.md) 与 `Scripts/collect_playtest_log.bat` 已就绪）
* **关卡 Agent 任务（按 [04](04_场景设计与Agent关卡开发指南.md) 执行）**：
  * 编写 `Scripts/Levels/bake_vs_dockyard.py`（**不加 `-nullrhi`**）生成静态关卡 `L_VS_DockyardGate.umap`：含 `200cm` 木栈道高台、4 级 `45cm` 台阶（替代 M5 规划的 `GridLink`）、半身箱子掩体（`95~110cm`）、四分之三掩体（`155cm`）、砖墙全掩体（`240cm`）、可破坏油桶与补给箱 `Cont_Supply_01`、可撬侧门 `Door_Side_01` 与禁撬铁门 `Gate_Dock_01`、4 个 Co-op `PlayerStart`、7 个固定 `Probe_*` 摄像机、`SkyAtmosphere` + 后处理曝光校正。
* **玩法切片内容**：
  * 2 名小队成员（调查员主角 + 带 `Guidance` 牧师队友） vs 2 名守卫（地面守卫 + 高台弩手）；已接入 `SKM_Manny_Simple` / `SKM_Quinn_Simple` + `ABP_Unarmed`。
  * `D_VS_GateGuard.sud`：4 条被动内心旁白（`Insight DC 11` / `Perception DC 12` / `Investigation DC 13` / `Persuasion DC 13`）+ 1 个白色游说检定（`Persuasion DC 12`，支持搜箱线索或牧师 `Guidance` / `Help` 解锁重掷）+ 1 个红色威吓检定（`Intimidation DC 14`，失败触发战斗）。
  * `Enc_VS_DockGate`：`NavMesh -> Grid` 平滑吸格进战 + GAS 攻击/治疗/`Prone`/`Poisoned` 回合 GE + 高地/掩体射界 + 借机攻击移动断点续走 + 阵亡转 `Corpse_*` 搜钥匙开门 + 战后回切 `NavMesh`。
* **可验证验收标准**：
  - [x] **关卡烘焙**：`L_VS_DockyardGate.umap` 由 `bake_vs_dockyard.py` 幂等产出（运行时烘焙 200 战斗格 / 9 实体 / 4 出生点 / 6 探针机位 / 6 层 Outliner；2026-12-06 重烘仍为 200 格，新增困难地形 9 格与出口区）。
  - [x] **数据资产**：`DT_Skills`(18) / `DT_Backgrounds`(6) 由 CSV 生成；`D_VS_GateGuard.sud` 已入库。
  - [x] **战斗链路**：`UTCDamageExecution`（`ExecCalc`）伤害/治疗 GE + `UTargetTagsGameplayEffectComponent` 规范状态 GE + `DT_StatusRules.csv` 19 条状态规则（禁行动/移动/反应、攻击优劣势、近战自动重击、豁免自动失败/劣势）+ 17 条动作定义（16 条玩家动作 + AI 处决）接入 `SubmitProposal` 与鼠标悬停预测。
  - [x] **对话观战复制**：`Client_UpdateDialogueView` + `FTCDialogueClientEvents` 已闭合（联机下发给发起者与观战队友）。
  - [x] **单人可玩入口**：`Run_Playable_Demo.bat`（独立窗口，不打开编辑器）；点地移动 / E 交互 / C 潜行 / F 触发遭遇或攻击 / 空格结束回合。
  - [x] **HUD 重构（CausalWorld 视觉语言）**：黑曜石面板 + 暖金描边 + 投影、42px 标题横幅 + 方形徽章、卡片列表 + 左强调条、检定 pill；对话控制台已于 12-06 重做为 **1480 双栏**（左叙事+检定拆带 / 右回应列表，行级悬停；旧 1080 版式作废），12-10 增补 **18 技能人格「心智内阁」窄带**（被动值降序、当前声线高亮）、**最多 186px 的滚动历史区**（新台词自动滚底）与 `-TCDemoDialogueChoices` 选项停点；战斗操作浮动提示。已用 `-TCHudShot` + `-TCHudShotDelay` 实机截图核验。
  - [x] **潜行姿态动画**：`ABP_Crouch` + `MM_Standing_To_Crouch` / `MM_Crouch_To_Stand` 过渡蒙太奇（资产移植自 CausalWorld），过渡期锁速。
  - [x] **吸格落格心**：修复防穿墙扫掠未忽略自身胶囊导致的全员兜底格问题，`fallback=0`；回归新增"脚底距格心 ≤5cm / Z 差 ≤3cm"断言。
  - [x] **战斗视线误判闭环（2026-12-03）**：采样射线命中目标自身胶囊导致攻击恒判「全掩体」→ 角色胶囊忽略 `ECC_TC_CombatLOS`；实跑确认反馈恢复为正常射程提示。
  - [x] **可走范围退化闭环（2026-12-03）**：`IsCellBlockedByObstacle` 改用对象类型查询，避免把 `BeginPlay` 时刻站在场上的角色烘成障碍；同一格位可达格 18 → 36，并提供 `-TCTurnDiag` 自证通道。
  - [x] **视觉探针通道**：`Run_Visual_Probes.bat`（`SceneCapture2D → PNG`），7 张图落盘并自带亮度门禁 `[12,210]`（含出口区机位）。
  - [x] **渲染基线修复**：方向光朝向/强度（4.5 lux）+ 后处理曝光（-1.6EV）+ SkyAtmosphere/SkyLight(0.65)；黑屏与过曝两个阻断问题已闭环。
  - [x] **无头回归 PASS（套件数以 README §6.1 为准，当前 14/14）**：`VS_RuleMath`、`VS_NavMeshToGridAntiWallSnap`、`VS_CorpseLootAndDeltaSave`、`VS_LevelBakeAndGridCoverage`、`VS_DialogueWhiteLockAndUnlock`、`VS_AntiSaveScumDeterminism`、`VS_CombatHeightLOSAndOA`、`VS_PlayerPawnIdentityAndStealth`、`VS_CombatActionsEquipmentAndUI`、`VS_RulesIntegrity`、`VS_SaveAndTurnIntegrity`、`VS_DownedAndDeathSaves`、`VS_ProgressionAndShortRest`、`VS_StatusRulesAndActions`。
  - [x] **对话与辅助闭环**：`D_VS_GateGuard.sud` 已导入为 `USUDSScript`、`DT_Checks_VS` 已生成、被动内心旁白/白检定锁态解锁/`Help`/`Guidance`/红检定入战已入代码与回归。
  - [x] **7 张探针图人工核验**：已完成 7 机位审图（新增 `Probe_07_ExitGate` 覆盖门扇/门柱/围栏/门后空地）（台阶与高台衔接无重叠、容器在地板内部、无黑屏/过曝/浮空/陷地）。
  - [x] **表现层占位特效（2026-12-03 夜间增补）**：`ATCCombatEffectActor` + `TCCombatVFX` 覆盖「烈火瓶抛掷→落点爆炸 / 命中火花 / 未命中灰点 / 治疗光团」，由世界事件驱动（ADR-07），`-TCDemoFireBomb` 飞行帧与爆炸帧核验；正式 `GameplayCue` 资产仍为 ⏳。
  - [x] **对话与背包交互完善（2026-12-03 夜间增补）**：对话双栏控制台（1480，原 1080 版式作废）+ 检定拆解横带 + 6 选项 + `Server_EndDialogue`；背包三栏（装备槽 / 物品表 / 详情动作）；存档卡片、搜刮表格、观察面板、通关结算同骨架；**8 面板 + 战斗 HUD 全部 1600×900 截图核验**。
  - [x] **实机反馈修复（2026-12-05）**：远程不自动前移、动画禁根运动 + 格心锚定、UI 输入闸门与模态遮罩、右键单位观察面板、粒子 LifeSpan 回收、倒地姿态与跳字、战况日志记录具体动作、敌我角色种子表统一（`FTCCharacterSeed`）
  - [x] **二轮实机修复（2026-12-05）**：借机攻击三处根因（单格移动/重复前进索引/距离基准）已修并补回归断言；倒地等状态按 `OnTargetTurnEnd` 正常到期（含标签兜底清除与 `AdvanceTurn` 重入锁）；受击/爆炸粒子强制回收（残留审计 0）；头顶血条订阅属性变化；观察面板去除实现说明文案
  - [x] **表现层与战术层质感（2026-12-05）**：战术覆盖层加描边、爆炸/火花规模上调、弩矢不再产生火焰爆炸
  - [x] **多路线闭环 + 结算（2026-12-05）**：社交路线经账本事实 `DockGate_Passed` 无钥匙开门（`AdditionalUnlockFacts`）；新增服务端出口区 `ATCExitZone`（`DockGate_Open` 成立即写 `VS_DockGate_Cleared`、广播 `LevelCompleted`、直写一次自动存档，账本事实去重）；`STCLevelCompletePanel` 按事实归纳通关路线；烘焙补南侧围栏 + 40cm 门缝（窄于胶囊、无 NavMesh）
  - [x] **存档位与检查点（2026-12-05）**：手动 `TC_Slot_00~02` + 自动 `TC_Auto_01~03` 滚动，`ReadSlotInfo` 只读 Header，两段式确认；战斗胜利 / 门解锁 / 任务推进触发检查点自动存档（全局 10s 冷却）
  - [x] **任务子系统（2026-12-05）**：`TCQuestDataAsset` 阶段机（事件条件 / 要求事实 / 下一阶段 / 完成事实），事件驱动 + 事实对账双轨推进（读档后必对账、单次每任务最多推进 16 阶段防环），任务日志改从子系统取数
  - [x] **规则与回合机缺陷闭环（2026-12-05~06）**：优势生效、攻击骰含攻击者、专注跨 ASC 清理、卸甲 AC 回落、三处漏网种子归口；被拒提案不推进骰面序号、奇袭按阵营、阵亡让出回合、`AdvanceTurn` 重入锁、AoE 按层过滤、战后清全部回合状态
  - [x] **困难地形与中毒来源（2026-12-06）**：进入困难格代价 ×2（`GetNeighbors` 唯一边权 + `ATCDifficultTerrainZone` 区域标记 + 关卡泥泞洼地 9 格）；新增投掷毒瓶 `PoisonBomb`（DC 13 体质豁免、失败 `1d4` 毒素 + 中毒 2 轮），使 `Poisoned` 首次具备玩家可达来源
  - [x] **倒地补刀与对话历史（2026-12-10）**：`ITCCombatant::ApplyFinishingBlow` 让相邻近战 AI 仅在「无清醒目标可达 + 倒地队员已 2 次豁免失败」时处决，普通倒地不被鞭尸；`VS_DownedAndDeathSaves` 直接断言远程/非相邻/无主行动拒绝与相邻处决的主行动消耗；对话历史固定高度滚动并自动滚底。
  - [x] **战斗动作全量数据化（2026-12-11）**：新增 `Content/Data/DT_CombatActions.csv`（45 列 / 15 条定义）与 `UTCCombatActionCatalog` 通用执行族；`UTCTurnManagerSubsystem` 的提交、结算、悬停预览只按 `ExecutionKind` 分发，`UTCGameplayAbility_Attack` 读 `HitStatus*`、`ATCCharacterBase` 读 `AnimationSlots`、HUD 读 `IconBadge / AccentColor`，删除按 `AbilityId` 的动画与结算 if 链；`VS_CombatActionsEquipmentAndUI` 补动画槽、VFX、PowerStrike 倒地、Shove 对抗、SacredFlame 豁免、FireBomb 燃烧、PoisonBomb DC 13、UsePotion `2d4+2` 断言。验收：编译 `Succeeded`、回归 13/13、探针 7/7、战斗 HUD 1600×900 截图核验。
  - [x] **状态规则表与控制动作（2026-12-12）**：新增 `Content/Data/DT_StatusRules.csv`（19 状态 / 22 列）与 `UTCStatusRuleCatalog`，回合机/AI/攻击求解/HUD 统一读规则标志；动作表扩到 17 条（16 玩家 + AI 处决），新增 `BlindingStrike`（命中后体质豁免失败目盲 2 轮）与 `HoldPerson`（感知豁免失败麻痹 2 轮，专注），新增 `SavingThrowStatus` 执行族并统一 `ResolveSavingThrow` 口径；`VS_StatusRulesAndActions` 覆盖麻痹近战重击、震慑豁免自动失败、束缚敏捷劣势、目盲 GE 生命周期与 CSV 列对齐。验收：编译 `Succeeded`、回归 14/14、探针 7/7。
  - [x] **对话优先交互（2026-12-06）**：左键 NPC 直接开对话；扒窃改为对话内选项（`TC_Pickpocket`，复用角色扒窃规则与距离校验）；开战仍由红色威胁检定承载；无对话对象保留动词菜单兜底
  - [x] **开场车卡（2026-12-06）**：`STCCharacterCreationPanel` **按数据条数铺职业卡 + 4 点六维加点 + 名牌字 + 开局技能栏实时预览** → `UTCItemCatalog::MakePlayerCardFromClass` → 覆盖角色卡 → `ATCCharacterBase::FinalizeDeferredInitialization` 补属性/装备/AC；车卡结果随存档持久化（`PlayerCard`），`-TCDemoCreate=<ClassId>` 自动确认供截图核验
  - [x] **验收工具链（2026-12-06）**：回归套件 9 → **11**（新增 `VS_RulesIntegrity` / `VS_SaveAndTurnIntegrity`）、探针亮度门禁 `[12,210]`、`Scripts/lint_suds.py`（`.sud` 静态检查，已作为回归前置步）、回归存档目录隔离 `SaveGames_Regression`
  - [ ] **独立 `-game` 5 分钟双路线实机手玩复核**（脚本化演示已覆盖 12 组 `-TCDemo*` 探针（含 8 个全屏面板的布局核验）；[检查单](M2_手玩检查单.md) + `Scripts/collect_playtest_log.bat` 已就绪，"人类连续 5 分钟双路线"仍未跑）。
  - [ ] **2 人 Co-op 联机冒烟**——**按当前优先级暂缓**。

### M3：横向扩展 I — D&D 5e SRD 完整职业、法术与休息体系（对齐 Gate 3）— 🟡 战斗动作数据化、装备 AC、模块化 UI 与表现层占位特效已落地
* **任务**：扩充 `DT_BaseClasses`（战士/游荡者/法师/牧师 Lv1–5）、全部 18 项 5e 技能与背景表、多武器词条（`Finesse`/`Reach`/`TwoHanded`/`Thrown`）、轻重甲与盾牌、10+ 标准 GAS `Infinite` 状态词条（`Blinded`/`Charmed`/`Frightened`/`Paralyzed`/`Restrained`/`Stunned` 等）、专注受伤 CON 豁免打断、1–3 环代表法术与短/长休；完成角色卡/背包/法术书/战利品/任务日志/暂停存读档 UI（沿用事件驱动 0-Tick Slate）；**战斗动作已迁移到 `DT_CombatActions.csv` + `UTCCombatActionCatalog` 数据驱动**（新增同类动作不再改回合机；`UTCAbilityDataAsset` 不再作为前置依赖）。
* **验收标准**：
  - [x] **核心战斗 ExecCalc、17 条动作定义（16 条玩家动作 + AI 处决，含毒瓶 `PoisonBomb` / 定身术 `HoldPerson` / 致盲击 `BlindingStrike`）、19 条状态规则表、装备 AC 持久化、18 技能角色卡/背包/悬停预测 UI** 已接入 `VS_CombatActionsEquipmentAndUI` / `VS_RulesIntegrity` / `VS_StatusRulesAndActions` 并 PASS，`CompileAllBlueprints` 0 错误 0 警告，1600×900 UI 截图核验通过；
  - [x] **角色动画全量替换（2026-12-07）**：32 段 Mixamo 动作 × 5 角色（160 个 AnimSequence）；探索四向走/跑、潜行、战斗持械/弩手瞄准、动作表 `AnimationSlots` 驱动、受击分级/死亡定格/起身；Hips 高度与 `-TCDemoAnim` 抓图核验；回归 13/13、探针 7/7。详见 [07_角色动画体系.md](07_角色动画体系.md)；
  - [x] **表现层与交互**：烈火瓶抛掷/爆炸、命中/治疗占位特效；对话历史与检定拆解、离开入口；背包装备标记与负重条（2026-12-03 夜间）；
  - [x] **动作定义数据驱动（2026-12-11）**：`DT_CombatActions.csv` + `UTCCombatActionCatalog` 已取代 `TryHandleSpellOrUtilityProposal` 的 `AbilityId` 分支；新增同类动作只加 CSV 行与角色 `AbilityIds`。动画、VFX、命中后状态、AI 选招与 HUD 均读同一份动作定义。`UTCAbilityDataAsset` 保留为未来可选的资产化包装，不再是迁移前置。
  - [x] **状态规则数据驱动（2026-12-12）**：`DT_StatusRules.csv` + `UTCStatusRuleCatalog` 集中声明控制权、攻击修正、检定与豁免标志；新增状态只加 CSV 行（必要时补一条 GE 映射），不再改回合机或攻击能力的 if 链。
  - [ ] 全职业 Lv1–5 成长树与更多法术/装备内容补全后完成 Gate 3 封板。

### M4：横向扩展 II — 跑团高自由度生态、任务网与门禁经济（对齐 Gate 3）
* **任务**：多 NPC/队友插话优先级网、角色 `Background.*` + `Persona.*` 声誉对话与修正、完整物体多动词矩阵（验尸/撬锁/偷窃/物理破门/环境机关）、`UTCQuestSubsystem` 多路径分支任务汇流与日志 UI、商店买卖议价与偷窃警戒联动、Co-op 远距离独立探索+分批入战与增援插序。
  > 现状（2026-12-06）：`UTCQuestSubsystem` 已从脚手架变为真正驱动任务日志的**阶段机**（事件 + 账本事实双轨、读档对账、16 阶段防环），但内容侧仍走内置注册表、**尚无 `TCQuestDataAsset` 内容资产**，多路径汇流属于本里程碑待办。
* **验收标准**：
  - [ ] 跑团多解回归 PASS（同一核心障碍至少验证社交、潜行撬锁/偷窃、法术绕过、破门强攻 3+ 路径收敛任务）；
  - [ ] 反向拦截测试 PASS（主线门拒撬锁、`Client` 越权操控非己方角色 RPC 被 Server 拒绝、商店超重/余额不足拒绝成交）；
  - [ ] 任务/商店/多人分队入战测试与截图验收。

### M5：横向扩展 III — 多层网格深化、AI 战术、管线巡检与封板交付（对齐 Gate 3.5 & Gate 4）
* **任务**：天桥/阳台双层重叠寻路、跳落坠落伤（`1d6/10ft`）、全形状 AoE 栅格、Utility Tactical AI（追高地/找掩体/避借机/集火治疗）、`TheChiBaCityEditor` 一键巡检（`EntityId` 唯一性 + `Grid ↔ NavMesh` 覆盖检查 + `.sud` Linter + `CompileAllBlueprints`）、Unreal Insights 抓帧与打包测试。
* **验收标准（Gate 4）**：
  - [ ] 全量无头回归（正/反向全集）100% PASS；全量视觉探针核验通过；独立 `-game` 与联机打包冒烟零崩溃/零 Ensure；
  - [ ] Insights 达标（回合切换 `< 16ms`、单次寻路 `< 2ms`、非活跃 UI 0-Tick）；全仓无密钥与本机绝对路径残留。

---

## 3. 下级 Agent 任务分发包模板

### 3.1 C++ 模块开发 Agent 模板

```text
【任务目标】<所属里程碑与模块名，如 M1 - TCGrid 核心与吸格状态机>
【必读基准】
- 架构与决策：docs/01_总体架构与技术决策.md
- 冻结契约：docs/02_模块接口与数据契约.md（第 X 节）
- 详细设计与联机：docs/03_核心子系统与联机设计.md（第 X 节）
- 工程规范：docs/05_工程规范与避坑检查清单.md
【允许编辑范围（Write Scope）】
- 源码：Source/<AssignedModule>/... 与 Config/DefaultGameplayTags.ini（仅登记本模块 Tag）
- 测试：Source/TCAutomation/Private/Suites/<Module>Suite.cpp
- 禁止改动：Plugins/SUDS/ 源码、Source/TCCore/ 已冻结接口、其他模块私有代码
【联机与状态要求】所有权威状态变更须加 HasAuthority() 与 Owner 校验，严禁双真相源
【交付证据（DoD）】
1. 一类一对 .h/.cpp，TC 前缀，无编译警告；
2. 至少 1 正向 + 1 反向自动化 Suite（接入 BenchmarkRunner）；
3. 给出 Build.bat 退出码 0 日志、Regression_Summary.json PASS 截图/输出。
```

### 3.2 关卡与场景构建 Agent 模板

```text
【任务目标】<如 M2 - 垂直切片关卡 L_VS_DockyardGate 制作与烘焙>
【必读基准】
- 场景开发规范：docs/04_场景设计与Agent关卡开发指南.md
- 工程避坑：docs/05_工程规范与避坑检查清单.md（Python 脚本禁止 -nullrhi / Z 贴合 / Mannequins 基座保护）
- 关卡内容规格：docs/06_里程碑Roadmap与Agent分发规约.md（对应里程碑节）
【允许编辑范围（Write Scope）】
- 烘焙脚本：Scripts/Levels/bake_<map>.py
- 关卡资产：Content/Maps/<MapName>.umap（严禁动用 Content/Characters/Mannequins/）
【交付证据（DoD）】
1. 可重复幂等执行的 Editor Python 烘焙脚本（无 -nullrhi 运行退出码 0）；
2. TheChiBaCityEditor 一致性巡检 PASS（EntityId 唯一 + Grid↔NavMesh 重合 + 碰撞 BlockAll）；
3. CompileAllBlueprints 0 错误 + 无头逻辑回归 PASS + Probe_01~06.png 全套固定机位截图。
```
