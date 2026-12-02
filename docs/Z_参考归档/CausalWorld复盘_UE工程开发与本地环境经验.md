# [Z 类只读归档] CausalWorld 复盘：UE 工程开发与本地环境经验

> **归档声明**：本文为上一代项目 `CausalWorld` 的历史复盘只读归档，仅作**本机硬件/UE5.6 编译环境配置与通用引擎避坑溯源**之用。其中属于 CausalWorld 专属的业务架构（如 `WorldState/WorldSimulation` 单体账本、纯徒手、离线语义 7-Slot 等）**不适用于本项目（TheChiBaCity 采用 Server 权威 GAS + Co-op 联机 + SUDS + 150cm 网格架构）**，现行开发一律以 [README.md](../../README.md) 及 `docs/01` ~ `docs/06` 为准。

---

# CausalWorld 复盘：UE 工程开发与本地环境经验

> **用途**：为下一个 UE 项目（TheChiBaCity）提供可执行的避坑手册与开工清单。
> **来源**：`E:\llmUsage\CausalWorld` 全部现行文档（A/B/C/Z 类）、源码、配置、脚本与实机测试产物；重点来自《07_UE5工程避坑手册》41 项事故复盘、《02_环境构建与自动化测试规约》、《06_类魂战斗与纯徒手配置指南》、《05_关卡内容与对话脚本配置指南》、动画重定向三份专项规约、《01_研发状态与交接看板》决策日志与《代码评审快速修复清单》。
> **原则**：只沉淀“下一次还会遇到”的规律；CausalWorld 的业务细节不作为新项目约束，数值仅作为已验证的参考基线。
> **日期**：2026-12-01

---

## 0. 一页速览：新项目开工前必须锁定的 12 条铁律

| # | 铁律 | 一句话理由 |
|---|---|---|
| 1 | **官方角色底座零污染** | `Characters/Mannequins/` 是动画蓝图二进制引用的基座，改名/移动/换骨架会引发不可逆断链 |
| 2 | **外部资产一律隔离** | Mixamo/模板/第三方包放 `Content/_ThirdParty/`，不与业务资产混居 |
| 3 | **资产只通过编辑器重命名/移动** | 磁盘改 `.uasset` 文件名必断引用；必须配合 `CoreRedirects` + `Fix Up Redirectors` |
| 4 | **世界状态只有一个写入口** | 血量、物品、悬赏、事实、关系全部走单写者事务，否则双真相源迟早打架 |
| 5 | **关卡静态入图 + Find-Or-Spawn** | 运行时全量销毁重建会导致编辑器视口与实机割裂、无法所见即所得 |
| 6 | **动画基准先对齐再导出** | Retarget Pose 写回骨架、掌骨进链、Translation Mode 非 None 是三大畸形根因 |
| 7 | **位移权威归代码** | 根运动 + FootIK + 自动转向三方互搏，必然滑步/锁脚/拧身 |
| 8 | **输入单通道** | 同一键位 `BindAction` + `BindKey` 会双派发；键位只维护在 `DefaultInput.ini` |
| 9 | **长任务异步等待** | 禁止高频轮询；无头命令必须 `-unattended -nullrhi -nosplash` |
| 10 | **编译性能三件套** | 关 UBA、`MemoryPerActionBytes=0`、`Intermediate` 挂 NVMe |
| 11 | **批处理工业化** | `.bat` 必须 CRLF、`chcp 65001`、条件 `pause`、透传退出码 |
| 12 | **双闭环验收** | 无头回归证明逻辑，固定机位截图证明观感；缺一不可 |

---

# 第一部分：UE 工程开发经验

## 1. 架构与代码组织

### 1.1 单类膨胀与 `*_Suffix.cpp` 文本切片

**踩过的坑**
- 早期 `CWGameModeBase.cpp` 3414 行、`CWHUD.cpp` 3645 行，逻辑、UI、测试、场景装配全部堆在一个类里。
- 第一轮重构采用“把一个类拆到多个 `ClassName_XXX.cpp`”的文本切片方案，编译能过，但职责边界仍然混乱，且违反 UE 一类一对文件的工程惯例。

**根因**
- 以“文件行数”而不是“职责边界”作为拆分依据。
- 用 `.cpp` 切片伪装模块化，没有引入 UE 原生组件/子系统边界。

**最终做法**
- 严格 **1 类 = 1 对同名 `.h/.cpp`**，禁止 `_Suffix.cpp`。
- 按 UE 原生架构下沉：
  - 角色能力 → `UActorComponent`（如 `UCWLocomotionComponent`、`UCWNPCPerceptionComponent`）；
  - 关卡/全局调度 → `UWorldSubsystem`（如 `UCWSceneSetupSubsystem`、`UCWVisualProbeSubsystem`、`UCWWorldClockSubsystem`）；
  - 无状态工具 → `UBlueprintFunctionLibrary` / 静态服务类；
  - 测试 → 独立 `UCWBenchmark*Suite` 类。
- 命名统一 PascalCase + 项目前缀（`CW`），阶段词（Step2/P1）不得进类名。
- 重构后 `CWGameModeBase` 降到约 664 行、`CWHUD` 降到约 699 行；最终 165 个源码文件（85 `.h` + 80 `.cpp` + 3 `.cs`），每批都通过编译 + 14/14 回归。

**新项目建议**
- 第一天就定死“一类一对文件 + 组件/子系统拆分”规范，不要等文件过千行再拆。
- `bUseUnity = false` 适合大型项目定位问题，但会显著增加编译单元数量；新项目应先评估团队机器性能，再决定是否关闭 Unity Build。

### 1.2 蓝图 CDO 残留导致 C++ 组件指针为 `nullptr`

**踩过的坑**
- 战斗按键完全无响应且零日志；`GetComponents()` 能看到 `CombatComponent` 实例存在，但 `Character->CombatComponent` 读出为空，`if (CombatComponent)` 一路静默跳过。

**根因**
- 工程经历 `AIWorld*` → `CW*` 全局重命名并配置了大量 `ClassRedirects`。
- 蓝图 CDO 在旧版本保存过该对象指针，重定向后解析失败被序列化为 `None`；实例化时 CDO 的 `None` 覆盖了构造函数 `CreateDefaultSubobject` 的赋值，组件变成“注册在组件列表里的孤儿”。

**最终做法**
- `BeginPlay` 与 getter 双重自愈：指针为空时 `FindComponentByClass<T>()` 回查。
- 进入关卡 3 秒后打印启动自检：控制器 / Pawn / 战斗组件 / 武器 / 招式段数 / 蒙太奇。
- 重命名纪律：类名/属性名一旦进入蓝图，必须同步 `CoreRedirects`，并在重命名后逐个重存蓝图 CDO。

**新项目建议**
- 前期尽量少改已进入蓝图的 C++ 类名/属性名；必须改时，把“CoreRedirects + 重存蓝图 + 启动自检”作为一次完整交付。
- 对关键组件 getter 一律做空指针自愈，避免“静默跳过”。

### 1.3 HUD/UI 越权承载业务逻辑

**踩过的坑**
- 扒窃掷骰、药品消耗治疗、对白世界变更等逻辑直接写在 HUD 绘制代码里，导致 UI 与因果逻辑强耦合、无法无头测试、改 UI 就改玩法。

**最终做法**
- 业务下沉到 `UCWInteractionFlowDispatcher` 与 `UCWWorldSimulation`；
- HUD 只负责表现与输入路由，返回纯数据结果结构（如 `FCWInventoryUseResult`、`FCWPickpocketAttemptResult`）。

**新项目建议**
- 先画“输入 → 业务服务 → 单写者 → 事件 → UI”的单向数据流；UI 层禁止直接改世界状态。
- 每个模态提供统一的 `CloseAllModalStates()`，避免背包/对话/搜刮/暂停同时为 true。

### 1.4 文档漂移与“设计目标写成既成事实”

**踩过的坑**
- 文档曾把“Telemetry HUD、双轨语义管线、战斧资产”等规划项写成既有能力，导致接手人与面试评审误判。
- 同一参数在多份文档出现多个口径（攻速、卡肉、血量、弹反窗口、武器数量）。
- 本次复盘仍发现：`02_环境构建与自动化测试规约` 写“155 个 `.h/.cpp`”，实测已 165；多处写“8 机位”，实际产出 9 张截图。

**最终做法**
- 建立 A/B/C/Z 文档分类与“唯一信源”规则：`Source/ + Config/ + Content/ + git log` > B 类规约 > A 类导读 > Z 类归档。
- 每个数字只在一处定义，其他位置只链接。
- 每次交付前跑无 BOM、相对链接存在性、代码路径存在性、索引同步四项检查。

**新项目建议**
- 文档与代码同一次提交；参数表只保留一个权威版本。
- 报数字必须带口径（统计时间、统计命令、是否包含生成文件）。

---

## 2. 世界状态、存档与确定性

### 2.1 双真相源：血量/属性各存一份

**踩过的坑**
- `SpecialStatsComponent::CurrentHealth` 与 `WorldState::EntityHealth` 各存一份，玩家初始生命未入库；读档复活 NPC 只改 Actor 不改世界状态，导致“活着的 NPC 打不动”。

**最终做法**
- 收敛为 `UCWWorldSimulation` 单写者统一受创/治疗/复活/同步；
- `WorldState` 是唯一真相源，组件只做表现与派生计算。

**新项目建议**
- 任何“可存档、可被多个系统查询”的数值，只允许一个权威存储；组件缓存必须可重建。
- 复活/读档路径要显式同步死亡名单与生命账本。

### 2.2 全量存档导致卡顿与膨胀

**踩过的坑**
- 直接序列化整张地图的所有 Actor，存档达到数十 MB，存读盘卡顿 1~2 秒。

**最终做法**
- **增量存档（Delta Save）**：只序列化与初始关卡不同的 Actor 与容器差量；
- 存档体积从约 50MB 降到 200KB 以内，存读盘约 50ms。

**新项目建议**
- 从第一天就设计“静态关卡基线 + 运行时差量”的存档模型，不要等地图变大再改。
- 明确哪些数据是“关卡静态”、哪些是“运行时状态”，避免重复存。

### 2.3 单槽覆盖损坏与 `.tmp/.bak` 原子写入

**踩过的坑**
- 直接 `SaveStringToFile` 覆盖唯一存档，进程被杀/断电后得到 0 字节损坏文件，读档崩溃；单槽覆盖还会造成“濒死存档死局”。

**最终做法**
- 三阶原子写入：写 `.tmp` → 校验非空/合法 JSON → 旧文件备份 `.bak` → 原子替换。
- 读档失败自动回退 `.bak` 并修补原文件。
- 滚动 3 槽 FIFO 自动存档（`AutoSave_01~03`）。

**新项目建议**
- 存档是玩家资产，必须按“数据库事务”对待；任何写入路径都要考虑中断。
- 旧存档兼容：新增字段缺失时走默认值，不要直接 `check`。

### 2.4 存档 JSON 字段级无保护、导入非事务

**踩过的坑**
- 大量使用 `GetStringField` / `GetIntegerField` / `GetBoolField`，字段缺失或类型不符时内部 `check` 崩溃。
- 导入先 `Empty()` 再逐项填充，中途失败留下“半清空世界”。

**最终做法**
- 外部输入字段统一 `TryGet*`，失败记日志并跳过/默认值。
- 先反序列化到临时状态，全部成功后再整体替换。

**新项目建议**
- 存档解析层视为“系统边界”，必须做类型/缺字段/版本兼容校验。
- 为存档写自动化篡改测试。

### 2.5 Checksum 只写不验、种子不还原、语义元组丢失

**踩过的坑**
- `Checksum` 写入存档头但全项目无人读取比对，防篡改形同虚设。
- `SaveGameSeed` 导出但导入不还原，防 S/L 机制失效。
- `FCWSemanticEntry` 的 `AtomicTuple` / `NativeFuncTags` / `ForgeryFlawTag` 未序列化，读档后证据链等价判定失效。
- 真实玩家路径把掷骰种子硬编码为常量，精密防 S/L 算法被绕过。

**最终做法**
- 读档时先校验 Checksum，不一致走 `.bak`。
- 种子用字符串存取（`int64` 转 `double` 会丢精度）。
- Export/Import 两端字段严格对称。
- 种子公式：`CityHash64(SaveGameSeed ⊕ NPC_GUID ⊕ QuestNodeID)`；筹码只改变门槛，不参与种子。

**新项目建议**
- 建立“存档字段清单”并与序列化代码双向核对；每新增一个状态字段，同时补导入、导出、兼容、回归。

### 2.6 防 S/L 被筹码掩码破坏

**踩过的坑**
- 早期把当前筹码位掩码并入随机种子，玩家反复勾选/取消一枚无关筹码即可刷新随机数，现场无成本 S/L。

**最终做法**
- 种子只绑定存档种子、NPC GUID、任务节点；筹码只影响难度阈值。

**新项目建议**
- 任何“确定性随机”都要问一句：玩家能改变哪些输入？这些输入是否应该改变随机结果？

---

## 3. 关卡与场景

### 3.1 运行时全量销毁重建 vs 静态入图

**踩过的坑**
- GameMode 开局销毁关卡已有实体并全量硬编码 `SpawnActor`，再运行时隐藏白盒。结果是编辑器视口与实机割裂，无法所见即所得调整细节。

**最终做法**
- **关卡资产承接静态摆位与实例参数，C++ 只做 `Find-Or-Spawn` 优先绑定**：
  - 按地图名识别关卡；
  - 按 `NPCID` / `InteractableID` / `ItemUniqueId` / 主题标签建索引；
  - 命中则沿用编辑态 Transform 与参数，仅补运行时注册；
  - 仅无头空地图才走代码兜底生成。
- 用 Python 烘焙脚本（`bake_town_sandbox.py` / `bake_mirehaven_abbey.py`）批量清理旧实例、固化材质与摆位。

**新项目建议**
- 第一天就定“静态入图 + Find-Or-Spawn”，不要用运行时生成掩盖关卡制作。
- 为每类实体定义稳定唯一 ID，并在 `BeginPlay` 做唯一性断言。

### 3.2 地面无碰撞导致陷地、Z 贴合错误导致浮空/半身入土

**踩过的坑**
- 地面石板 `Collision = NoCollision`，角色站立时穿过视觉地面陷入 -4.5cm。
- 直接把 `LineTrace` 的 `ImpactPoint.Z` 赋给 Actor：道具下半截穿地；NPC 胶囊原点在腰部，直接赋值导致下半身 96cm 全部入土。

**最终做法**
- 地面网格 Collision Preset 必须 `BlockAll` / `WorldStatic`。
- 贴合公式：
  - 物品：`Z = ImpactPoint.Z + 15.0f`；
  - NPC：`Z = ImpactPoint.Z + CapsuleHalfHeight`（当前 96cm，代码用 98cm 含余量）。
- 道具生成后开启 Chaos，0.6s 后 `PutRigidBodyToSleep()`。

**新项目建议**
- 把关卡碰撞检查做成启动自检或烘焙脚本的一部分，不要靠肉眼。
- 所有“地面吸附”统一走一个工具函数，禁止各写一套。

### 3.3 幽灵克隆 NPC 与重复 ID

**踩过的坑**
- 编辑期 Alt+拖拽复制 NPC，未改 `NPCID` 与 GUID；运行时静态实例与代码生成实例重叠，出现多个同名 NPC，攻击/事件只命中其中一个。

**最终做法**
- `clean_town_level.py` 扫描并清理重复实例；
- `BeginPlay` 注册断言禁止同一 `NPCID` 二次注册；
- 固定角色在地图中保持单一权威实例。

**新项目建议**
- 唯一 ID 由编辑器细节面板强制配置，运行时注册中心做冲突检测。
- 复制 Actor 后必须重新生成 ID，最好用脚本校验。

### 3.4 导航网格与地面动态生成

**经验**
- 关卡静态物体移动后出现 `NAVMESH NEEDS TO BE REBUILT`：将 `Project Settings → Navigation Mesh → Runtime Generation` 改为 `Dynamic`，或手动 `Build Paths`。
- 运行时生成的场景必须确保 `NavMeshBoundsVolume` 覆盖，且地面碰撞正确。

### 3.5 交互提示与尸体分流

**踩过的坑**
- 击杀 NPC 后准星仍显示 `[E] 对话 【已阵亡】`，按 E 无响应。
- 根因：交互检测遇到 `IsDead()` 直接 `return false`，HUD 提示未区分活体/遗体。

**最终做法**
- 死亡时创建 `Corpse_<NPCID>` 容器并放入战利品；
- 交互分流：活体 → 对话；遗体有物 → 搜刮面板；遗体空 → 灰色提示；
- 提示投影到目标三维锚点正上方，而非屏幕固定位置。

**新项目建议**
- 交互提示与交互行为必须由同一套“目标状态机”驱动，避免提示与响应不一致。

### 3.6 门禁与潜行漏洞

**踩过的坑**
- 大门 `RequiredKeyID` 只有声明没有读取点，击杀守卫拿到的钥匙无法开门。
- `CanStealthBypass` 允许空手凭默认 `Lockpick >= 30` 撬开主线门，导致潜行速通绕过全部设计。
- 门锁逻辑未区分“普通门可撬”与“主线出口不可撬”。

**最终做法**
- `CanInteract` 同时校验事实、钥匙、开锁器实物与潜行蹲伏；
- 钥匙解锁经单写者消费；
- 主线出口 `bAllowLockpickItem = false`，普通门才允许物理开锁器。

**新项目建议**
- 每个门禁画一张“条件矩阵”：事实 / 钥匙 / 工具 / 姿态 / 权限，逐项写测试。
- 所有“绕过”路径都要显式设计，不能由默认技能值意外产生。

---

## 4. 输入系统

### 4.1 同一键位 `BindAction` + `BindKey` 双派发

**踩过的坑**
- 鼠标左键点一次出两刀；`X` 重击同理，第二次被状态机当作预输入。
- 根因：`SetupPlayerInputComponent` 同时做了 `BindAction("Attack")` 与 `BindKey(LeftMouseButton)`。UE 5.6 会把 ActionMapping 与 KeyBindings 的 chord 在同一轮全部派发，`bConsumeInput` 不影响同帧已收集的 chord。

**最终做法**
- **单通道原则**：同一键位只存在一处绑定，统一维护在 `Config/DefaultInput.ini` 的 `+ActionMappings`，代码只 `BindAction`。
- 攻击入口加 60ms 去抖窗。
- 可观测断言：一次点击只打一行 `[Input] OnLeftClick 派发`。

**新项目建议**
- 输入映射只保留一个权威文件；代码中禁止 `BindKey` 与 `BindAction` 混用。
- 为每个战斗按键加“派发次数”日志或自动化断言。

### 4.2 独立视口 `-game` 下 WASD 失灵

**踩过的坑**
- PIE 正常，独立窗口 WASD 无响应。
- 三重根因：
  1. `DefaultInput.ini` 配了 `EnhancedPlayerInput`，C++ 却用 Legacy `BindAxis`；独立 `-game` 下未挂 IMC 会把 Legacy 轴静默丢弃（PIE 有编辑器 Fallback）。
  2. `UnrealEditor-Cmd.exe -log` 抢前台焦点，角色未设置 `FInputModeGameOnly`。
  3. `SellToggle` 占用了 `Key=S`，向后移动消息被消费。

**最终做法**
- 明确输入栈版本（Legacy 或 EnhancedInput），不要混用。
- `BeginPlay` / `PossessedBy` 强制 `FInputModeGameOnly` 并隐藏鼠标。
- 检查所有 ActionMapping 是否有重复键位。
- 启动脚本优先用 `UnrealEditor.exe`（WinMain GUI）而非 `-Cmd`，减少控制台抢焦点。
- 极端情况下在 `Tick` 做物理键轮询兜底（`IsInputKeyDown`）。

**新项目建议**
- 新项目若用 EnhancedInput，就从第一天统一 IMC + `UInputAction`，不要保留 Legacy 兼容层。
- 做一个“输入健康检查”启动日志：当前输入类、已绑定 Action、重复键位。

### 4.3 F5 被引擎调试命令占用

**踩过的坑**
- 游戏内按 F5 想快速存档，画面变成全绿 Shader Complexity 视图。
- 根因：`Engine/Config/BaseInput.ini` 默认 `DebugExecBindings=(Key=F5,Command="viewmode shadercomplexity")`。

**最终做法**
- 项目 `DefaultInput.ini` 显式覆盖/清除该绑定；
- 不再依赖 F5/F9 等引擎功能键，改用 `Esc` 暂停菜单提供存读档按钮。

**新项目建议**
- 开局扫描 `BaseInput.ini` 的调试键位，建立自己的“禁用列表”。
- 功能键统一走 UI，不做全局硬绑定。

---

## 5. 角色、动画与重定向

### 5.1 骨架污染：v1 Mixamo/YBot 重定向为何失败

**踩过的坑**
- 重定向后全员平躺/90° 倾斜、T-Pose 滑步、手腕内折、五指穿模。
- 三类硬冲突：
  1. Mixamo T-Pose vs Manny A-Pose 基准错配；
  2. Manny 每指 4 节（含掌骨），Mixamo 3 节，链起点错位导致手掌塌陷；
  3. 在 Retargeter 中把调整后的姿势 “Save as Skeleton Reference Pose”，永久污染主骨架。

**最终做法**
- 废弃 v1 口径，按 v2 指南重做：
  - **先建全部链，再对齐 Retarget Pose，最后导出**；任何新增链都回到第一步。
  - 手指链 3 节对 3 节，掌骨不进链；Manny 端从 `index_01_l` 开始。
  - 所有 FK 链 `Translation Mode = None`（纯旋转）。
  - Retarget Pose 只保存在 Retargeter 资产内，绝不写回骨架。
- 污染后的黄金自愈：从引擎模板重新复制干净的 `SK_Mannequin` / `SKM_Manny_Simple` / `ABP_Unarmed` 覆盖。

**新项目建议**
- 第一天锁定“官方骨架 + 外部动画隔离”策略；外包交付前先发《动画资源委托与交接规约》，把掌骨、末端骨、绑定手型、帧率、In-Place 写进验收。
- 重定向验收只看三件事：手指能伸直能握拳、脚不穿地、无整体漂移。

### 5.2 Mixamo 动画缺 IK 曲线导致 45° 倾斜、双脚锁死

**踩过的坑**
- 持械/潜行步态一移动，角色上半身前倾 45°、双脚钉在世界原点、腿部像橡皮人拉伸。
- 根因：官方 `ABP_Unarmed` 末端接了 `CR_Mannequin_FootIK`，它依赖 `ik_foot_root/l/r` 曲线；Mixamo 重定向动画没有这些曲线，ControlRig 采样空值后把脚目标锁到世界原点 (0,0,0)。

**最终做法**
- 持械变体动画蓝图直接旁路 ControlRig：`BlendSpace → DefaultSlot → Output Pose`。
- 现行 `ABP_Unarmed` 通过 `bIsCrouching` 对 `ControlRig_0` 做蹲伏旁路，站立保留 IK。
- 若必须保留 IK，把 `Slot 'DefaultSlot'` 拖到 Control Rig 之后，让蒙太奇姿态绕过 IK。

**新项目建议**
- 外部动画接入前先确认是否带 IK 曲线；没有就规划好 Bypass 路径。
- 把“IK 旁路”做成动画蓝图的显式开关，不要靠临时改图。

### 5.3 根运动 + FootIK + `bOrientRotationToMovement` 三方互搏

**踩过的坑**
- 连招时角色原地滑步；第三段飞踢在蒙太奇预览正常，实机腿踢不出来、脚像钉在地上、身体扭曲。
- 根因：攻击蒙太奇开启 `bEnableRootMotion`，AnimBP 用 `RootMotionFromMontagesOnly`；根运动推胶囊、`bOrientRotationToMovement` 抢朝向、FootIK 把脚钉回地面，三者目标矛盾。蒙太奇预览不挂 AnimBP，所以“看着是好的”。

**最终做法**
- `bAllowMontageRootMotion = false`，Tick 中把 AnimInstance 置为 `IgnoreRootMotion`：**动画只表演，胶囊位移 100% 由代码控制**。
- 被删掉的位移用代码补：飞踢在 22% 进度补垂直冲量 `FinisherHopVelocity = 320`；突进用 `AttackLungeSpeed`（默认 220）。
- 验证：连招全程 X/Y 坐标恒定，只有 Z 变化（108 → 约 160 → 108）。

**新项目建议**
- 先决定“位移权威”归谁：代码 or 根运动。不要两套并存。
- 对带大位移的战技，优先 `Force Root Lock` + 代码位移，而不是完全依赖根运动。

### 5.4 蹲伏：胶囊瞬变、0.5s 输入锁与 pelvis 位移闪现

**踩过的坑**
- 按 C 蹲下时角色抽搐、陷入地面或悬空；半蹲移动时头前伸、脚留在后方。
- 早期用过渡蒙太奇 + 强制 WASD 锁 0.5s，手感很重；Mixamo 潜行动画把水平位移烘进 `pelvis` 而非 `root`，`bForceRootLock` 锁不住，循环播放时反复闪现回弹。

**最终做法**
- 改用原生 `ACharacter::Crouch()` / `UnCrouch()`，胶囊在 96cm / 56cm 间自适应；
- `UCWCharacterAnimInstance::bIsCrouching` 驱动 `ABP_Unarmed` 站/蹲 `BlendListByBool` + `ControlRig_0` 蹲伏旁路 + `UpperBody` 半身叠播；
- 彻底移除 0.5s WASD 锁；
- 蹲伏动画重烘焙剥离 `pelvis` 水平偏移（从 133cm/341.5cm 降到 3~3.8cm 自然摆动）；
- 站立网格 `Z = -96cm`、蹲伏 `Z = -56cm`，玩家 Mesh 禁用 `ECC_Visibility` 避免 FootIK 自碰撞。

**新项目建议**
- 姿态切换优先用引擎原生 Crouch，不要自己写胶囊缩放 + 锁输入。
- 外部动画接入前检查根位移到底烘在 `root` 还是 `pelvis`；后者必须重烘焙。
- 站/蹲的网格相对 Z 与胶囊半高必须成对校验。

### 5.5 动画步幅与移速脱节（太空步）

**踩过的坑**
- 按 W 直接拉满 `MaxWalkSpeed`（早期 500~600 cm/s），动画步幅只有 180~220 cm/s，出现 3 倍滑步；潜行则低速拖曳。

**最终做法**
- 建立三档基准速度并与动画步频 1:1 匹配：
  - `WalkSpeed = 200 cm/s`
  - `JogSpeed = 480 cm/s`
  - `SneakWalkSpeed = 212 cm/s`（与 `MM_Sneaking_Forward` 1.07x、混合空间 `Y=218.0` 匹配）
- 支持 CapsLock 走跑切换、`[` / `]` ±20 cm/s 微调、控制台命令。

**新项目建议**
- 每个移动动画都记录“自然步频”，移速从动画反推，不要先定速度再找动画。
- 把“步频-移速匹配表”作为动画验收项。

### 5.6 资产磁盘改名/目录移动导致动画蓝图断链

**踩过的坑**
- 把 `.uasset` 在文件管理器里改名/移动，启动后角色 `Anim Class` 变 `None`，AnimBP 内部 `Sequence Player` / `BlendSpace Player` 全部报红。
- 根因：`.uasset` 头部序列化了绝对包路径；AnimGraph 节点在二进制 `FObjectImport` 中硬编码动画序列/混合空间路径，`PackageRedirects` 在 AnimBP 编译期构建节点依赖树时不穿透。

**最终做法**
- 官方 `Characters/Mannequins/` 目录物理不可破坏；
- 业务动画蓝图/蒙太奇放 `Content/Combat/` 或 `Content/Core/Blueprints/`，通过 Slot 接入；
- 重命名必须走编辑器 F2 或 `unreal.EditorAssetLibrary.rename_asset()`，随后 `Fix Up Redirectors in Folder`；
- 必要时配 `CoreRedirects`（`+PackageRedirects` / `+ClassRedirects`）；
- 资产移动后跑 `-run=CompileAllBlueprints -unattended -nullrhi -nosplash`。

**新项目建议**
- 把“官方基座目录不可动”写进团队规范；业务包装层继承基座，不直接改基座。
- 资产重命名/移动视为高风险变更，必须单独提交 + 全量蓝图编译 + 双闭环回归。

### 5.7 `ABP_Unarmed` 命名误导

**踩过的坑**
- 名字叫 “Unarmed”，开发者以为只能用于徒手，不敢在里面放持械/蹲伏逻辑，派生出一堆冗余动画蓝图。

**经验**
- 动画蓝图命名应体现“角色状态机”而非“某套武器”；必要时用业务包装层 `ABP_CWCharacter` 继承基座。
- 现有 `ABP_Unarmed` 已承担站/蹲、上半身叠播、FootIK 门控，是角色主动画蓝图。

**新项目建议**
- 动画蓝图按“角色主状态机 / 武器变体 / 特殊覆盖”三层命名，避免功能名误导。

### 5.8 武器缩放二次相乘导致“隐形细针”

**踩过的坑**
- 视口预览正常的武器，进游戏变成几毫米细针甚至不可见。
- 根因：数据资产残留 `RelativeScale = (0.06, 0.06, 0.90)`，骨骼插槽又被缩放 0.05，最终世界缩放 `0.05 × 0.06 = 0.003`。

**最终做法**
- 数据资产 `RelativeScale = (1,1,1)`、`RelativeLocation/Rotation = 0`、`WeaponGripSocketName = None`；
- **骨骼插槽是唯一权威**：位置、旋转、缩放全部在 `hand_r_socket` 上调；
- `AttachToComponent` 用 `SnapToTargetIncludingScale`。

**新项目建议**
- 任何“父子双重变换”都要立刻怀疑二次相乘；统一“只在插槽调一次”的装配规范。

### 5.9 手部插槽在腕关节而非掌心

**经验**
- `hand_r` 骨骼原点在腕关节，直接挂武器会横穿手腕；有 8~12cm 解剖距离。
- 三种方案：
  1. 平移 `hand_r_socket` 到掌心（官方推荐）；
  2. 挂到 `middle_metacarpal_r` 掌骨（天然在掌心）；
  3. 虚拟骨骼 `VB hand_r_middle_01_r`。
- IK Retargeter 的链止于手腕，掌骨/手指/插槽/虚拟骨完全不在重定向链内，添加它们对 IK 重定向影响为 0%。

**新项目建议**
- 第一天就把 `hand_r_socket` 调到掌心拳眼，并作为全项目武器唯一挂点。
- 不要在数据资产里做第二次偏移。

### 5.10 双手武器 Left Hand IK 的取舍

**经验**
- 当前纯动画双手握持 90%+ 帧贴合，实战高速挥砍下 1~2cm 偏差不可见；过早引入 Two-Bone IK 容易产生反关节抖动。
- 备用方案已归档：武器网格体预制 `Grip_LeftHand` 插槽，AnimGraph 在 `DefaultSlot` 之后接 Two-Bone IK，`Alpha` 仅双手武器为 1，其他强制 0。

**新项目建议**
- 先验证纯动画质量，再决定是否上 IK；IK 是修正手段，不是默认配置。

---

## 6. 战斗与打击感

### 6.1 全局 Time Dilation 做顿帧导致世界冻结

**踩过的坑**
- 命中瞬间调用 `SetGlobalTimeDilation(World, 0.05f)`，结果摄像机、输入、背景粒子、所有 NPC 全部冻结 1.6 秒（0.08s 计时器被世界时间拉长 20 倍），玩家体感像死机。

**最终做法**
- 只对攻击者与受击者设置 `CustomTimeDilation = 0.05f`；
- 用不受时间膨胀影响的真实计时器在 0.08s 后恢复；
- 世界其余部分与摄像机保持正常。

**新项目建议**
- 顿帧永远用局部时间膨胀；全局时间膨胀只用于调试慢放。
- 计时器明确 `bAffectedByTimeDilation`。

### 6.2 判定朝向硬编码 `ActorForwardVector`

**踩过的坑**
- 手臂斜挥/侧踢时，三个判定球永远指向角色正前方，视觉命中但判定在别处。

**最终做法**
- 拳击沿 `lowerarm → hand` 的真实空间向量；飞踢沿 `calf → foot → ball`；
- 三点扫掠 + 躯干核心门禁：命中点距 `spine_03` 2D 距离 ≤75cm（终结技 ≤110cm），杜绝擦边命中；
- 骨骼网格碰撞设 `QueryOnly`，让扫掠穿透粗糙胶囊直接打骨骼。

**新项目建议**
- 判定几何必须从动画骨骼实时推导，禁止用角色朝向代替肢体朝向。
- 为判定加可视化（`DrawDebugCapsule`）与慢放验证。

### 6.3 战技被判成拳击

**踩过的坑**
- 按 V 放回旋踢，视觉是腿法，判定球仍在右拳；代码硬编码 `bIsKick = (AttackType == Light3)`，战技类型是 `WeaponArt` 所以返回 false。

**最终做法**
- 数据结构开放 `bIsKickAttack` 与 `CustomTraceSockets`；
- 多级识别：显式标记 → 招式类型 → Section 命名（`Attack_03`/`Melee03`）→ 名称语义（`Kick`/`Spin`/`Leg`）；
- `AnimNotifyState` 统一通过识别器取采样插槽。

**新项目建议**
- 判定部位由数据驱动 + 命名约定双重识别，避免新增招式类型时漏配。

### 6.4 判定球过细、AI 过于机动导致挫败

**踩过的坑**
- 判定球半径仅 7cm，稍有角度就漏检；敌人 33% 高频翻滚、收招倒车、近身后跳，破坏沉稳拼刀。

**最终做法**
- 原生扫掠半径 14cm；拳击采样延伸 50cm、飞踢 32cm；
- 敌人翻滚概率降到 5%，受击 60% 架盾 / 30% 硬抗，挥空后摇 1.2~1.8s、拉扯移速 30cm/s；
- 起手前踏 220 cm/s，避免原地空挥。

**新项目建议**
- 手感参数集中到一张唯一参数表，调参在组件 Details 面板完成，不反复编译。
- 先做“判定可视化 + 慢放”，再谈数值。

### 6.5 战斗系统过度耦合武器网格

**踩过的坑**
- 早期多武器热切 + 物理武器挂载 + 白盒圆柱判定，导致“空手举棍”、动画残留、缩放错乱、判定与视觉不一致。

**最终做法**
- 战略收敛为纯徒手：`GetWeaponMeshComponent()` 恒返 `nullptr`，判定走人体骨骼；
- 多武器数据资产保留为备用库，按《武器系统剥离与重新装载指南》可无损恢复。

**新项目建议**
- 先验证“最小可玩闭环”，再扩展武器种类；不要一开始就做多武器全链路。
- 武器系统与动画/判定/UI 的耦合点要提前画清楚。

---

## 7. AI 与 NPC 生态

### 7.1 行为树与 `Tick` 双模无互斥 + 三重移动叠加

**踩过的坑**
- `ACWAIController::Tick` 与 BT 任务同时驱动 NPC；`MoveToLocation` + `AddActorWorldOffset` + `AddMovementInput` 三套移动叠加，出现抽搐、漂移、卡墙。

**最终做法**
- `bDrivePackagesFromBehaviorTree` 做模式开关；
- BT/Tick 单帧守卫互斥；
- 统一 `MoveNPCTowards` 单一移动管线；
- 行为包优先级：对话(200) > 战斗(100) > 逃跑(80) > 情报通报(72) > 领地驱离(68) > 探查(50) > 问候(30) > 工位/巡逻/漫步(10~18)。

**新项目建议**
- AI 移动只允许一个出口；行为树与手写 Tick 二选一，或显式互斥。
- 行为包优先级表第一天就定，避免后期“谁抢谁”不可预测。

### 7.2 让 LLM 输出物理动作/坐标

**踩过的坑**
- 0.5B 小模型直接生成 `Goto(x,y)` / `Interact(Object)` / `Attack(Target)`，NPC 撞墙、抽搐、门口发呆。
- 根因：物理寻路需要高频动态障碍处理，模型推理延迟数十毫秒到数秒，且离散坐标无法感知碰撞。

**最终做法**
- **严禁模型输出底层物理动词与坐标**；
- 模型只输出抽象决策等级/行为包 ID；
- 寻路、避障、攻击全部交给 UE 原生 NavMesh + 行为树。

**新项目建议**
- 把“AI 只做决策，不做物理”写成架构红线。
- 任何 AI 输出都要经过确定性执行层翻译。

### 7.3 主线程同步等待推理结果

**踩过的坑**
- 在 GameThread 用 `FEvent->Wait(50ms)` 等后台计算，掉帧甚至死锁（后台线程又向主线程同步派发）。

**最终做法**
- 全异步 + 延迟隐藏：
  - 请求发出后 NPC 播 0.6~0.8s 沉思动作；
  - 结果通过 `AsyncTask(ENamedThreads::GameThread, ...)` 回主线程；
  - 支持 `CancelRequest()`（Esc 取消）。

**新项目建议**
- GameThread 禁止任何 `Wait`；所有长耗时统一异步任务 + 完成回调。
- UI 必须提供取消路径。

### 7.4 尸体/死亡状态未分流

见 §3.5。

### 7.5 NPC 生态分层

**已验证的 4 层框架**
- Layer 1：`UCWWorldClockSubsystem` 昼夜时钟 + `FGameplayTagQuery` 效用调度 + 特质修正；
- Layer 2：`UCWSmartObjectRegistrySubsystem` 多槽位工位预约（Acquire → Navigate → Align → Execute → Release，租约防死锁）；
- Layer 3：`UCWKnowledgePropagationSubsystem` 目击者 → 线人 → 权威节点认知传播，写回 `NPCBeliefs`；
- Layer 4：`UCWTerritoryEscalationComponent` 四级非语言领地驱离（注视 → 警告 → 抵近 → 缉拿 → 退回自愈）。

**新项目建议**
- NPC 生态从“站桩对话”升级为“时钟 + 工位 + 传播 + 领地”四层，可跨地图复用。
- 所有认知写回必须走单写者，不允许 AI 直接改世界。

---

## 8. 语义 AI 接入（如果新项目也用 LLM）

### 8.1 自由台词幻觉污染世界

**踩过的坑**
- 早期让模型直接生成台词并决定行为，出现“NPC 口头答应交钥匙但门打不开”“空手白嫖奖励”。

**最终做法**
- **AI 只输出结构化决策提案**，不直接改世界；
- 提案经 `UCWActionValidator` 硬/软门禁，再由单写者原子提交；
- 越权提案原地覆写为安全拒答 `Verb.None`。

**新项目建议**
- 把“提案 → 门禁 → 单写者 → 事件 → 表现”写成唯一合法链路。
- 硬门禁查客观真值与库存/权限；软门禁查 NPC 局部认知，保留合理欺骗。

### 8.2 预门控自由台词导致剧透/状态错位

**踩过的坑**
- Stage 1 让模型同时输出 7-Slot 与 `[D:...]` 台词，门禁前就可能剧透或说出与最终裁决矛盾的内容。

**最终做法（方向二，现行主用）**
- Stage 1 严格只输出 7-Slot `[T][M][E][F][R][A][X]`；
- 门禁裁决后，`UCWTextAssembler` 先生成确定性草稿 `DraftDialogue`；
- Stage 2 仅凭已批准裁决 + 公开显示名做异步润色，`SanitizePolishedDialogue` 防内部 ID/协议泄露；
- 超时/取消/Mock/无头时瞬时回退方向一（纯静态表）。

**新项目建议**
- 先做“无 AI 也能玩”的确定性台词兜底，再加润色层。
- 润色层输入绝不能携带内部键名/未公开真相。

### 8.3 台词查表笛卡尔积爆炸

**踩过的坑**
- `30 原型 × 6 情绪 × 6 反馈 × 7 原因 = 7,560` 条整句台词，策划无法维护。

**最终做法**
- A+B+C 正交拆分：
  - A 态度前缀（按原型+情绪）；
  - B 逻辑核心（按反馈+原因，与原型解耦）；
  - C 个性尾句（按原型口癖）；
- 252 条片段组合出 864 种呈现。
- 进一步把 B 段拆成“实体物理轨 / 事实情报轨”，避免“把口信递到手里”的语法出戏。

**新项目建议**
- 台词先做正交片段，不要写整句矩阵。
- 实体道具与口头事实必须分轨，否则语法必然穿帮。

### 8.4 SSE 流式断流熔断的归档

**经验**
- 早期为了防剧透/省流量，做“收到首行 5-Slot 后物理掐断 SSE”。
- 后来运行时禁止 AI 生成自由台词，气泡文本全部来自静态表，流式断流失去意义；改为标准异步 HTTP + `CancelRequest()`。
- 若未来重启受控自由长文本，再考虑解封。

**新项目建议**
- 不要为了“看起来像流式”而增加复杂熔断；先明确 AI 到底生成什么。

### 8.5 0.5B 离线 POC 的六个教训

| 教训 | 结论 |
|---|---|
| 分词器未扩展 | 通用分词器把 `[T:DECISIVE]` 拆成 7 个 Token，输出 29 Token；扩展 74 个专用 Token 后降到 15 Token，是端侧可行的硬前提 |
| ONNX 无 KV Cache | 每生成一个 Token 重跑整段 Prefill，CPU 延迟超标 37~107 倍；必须导出带 KV Cache 的图 + 骨架前缀复用 |
| VTune 采样冲突 | VTune 内核模块与 CUDA 高负载冲突导致段错误/死机，永久禁用 |
| 构造金标错误 | W4 首轮 FAIL 的根因是金标模板 Bug，不是学生模型；教师仲裁后 4 PASS |
| 静态硬护栏误杀 | `Forged × DECISIVE → Reject` 会误杀合法的双重伪证对质剧情；应做契约感知型动态校验 |
| 端侧模型边界 | 0.5B 最终“有条件 No-Go”，永久封存，不集成客户端；云端异步 API + 本地 Mock 更务实 |

**新项目建议**
- 如果新项目要做端侧模型，先做 Token 预算 + KV Cache + 目标硬件延迟三项预研，再谈效果。
- 评测金标必须独立审计，不能默认“模型错”。

### 8.6 异步 HTTP 的工程细节

**已验证做法**
- 标准 `IHttpRequest`，`Config/aiworld_llm.json` 存 endpoint/key/model（**该文件已被 `.gitignore` 排除**）；
- 非思考模式（`enable_thinking=false`）降低首响；
- 原始 `ReqId` 兜底，失败降级时复用原 ID 防异步等待卡死；
- 全链路日志 `[AI-REQ]` / `[AI-RESP]` / `[AI-GATE]` 落盘 `Saved/Logs/AI_Interactions.log`；
- `cw.Semantic.UseMock 0/1` 双轨切换。

**新项目建议**
- 密钥永远不进仓库；用环境变量或本地忽略文件。
- 日志要能复盘“输入 → 原始输出 → 门禁裁决 → 最终台词”四段。

---

## 9. UI / HUD

### 9.1 Canvas 全量绘制导致每帧 Slate 递归

**踩过的坑**
- 属性/背包面板每帧重绘，复杂界面开销大。

**最终做法**
- 现代 UMG `UCWUserWidget` + `UCWInventoryWidget`；
- `UInvalidationBox` 缓存静态几何，只在属性/背包/升级事件时 `InvalidateLayoutAndVolatility()`；
- 多播委托 `OnSpecialStatsChanged` / `OnCarryWeightChanged` 驱动，0-Tick 轮询；
- HUD 配置 `InventoryWidgetClass` 时由 UMG 接管并旁路 Canvas，无头时回退 Canvas。

**新项目建议**
- 静态 UI 一律缓存；高频数值与低频结构分离（动静分离）。
- 事件驱动优先，禁止在 UI `Tick` 里轮询业务数据。

### 9.2 模态状态残留

**踩过的坑**
- 打开对话时未清理背包/搜刮状态，多个 `bIs*Active` 同时为 true。

**最终做法**
- 统一 `CloseAllModalStates()`，所有 `Open*()` 先调用再置自身。

**新项目建议**
- 模态管理器做成唯一入口，禁止各 UI 自己改布尔。

---

## 10. 测试与验收

### 10.1 只用 PIE 肉眼看，没有自动化

**踩过的坑**
- 早期改动靠手动点，回归靠记忆；后期系统复杂后无法保证不破坏旧功能。

**最终做法：双闭环**
1. **无头自动化回归**：`-nullrhi -unattended -nosplash -aiwbench -aiwscenario=...`，输出 `Regression_Summary.json` / `SEAL_BENCHMARK_CERT.txt`。
2. **多机位视口探针**：独立窗口定时截图（城镇 9 张、修道院 9 张），逐张肉眼核验。
- 任何涉及 C++ 逻辑、动作、移速、运镜、UI 布局、关卡实体的改动，必须双闭环通过才算完成。

**新项目建议**
- 第一天就搭最小无头回归框架（哪怕只有 3 个 Suite），之后每加一个系统补一个 Suite。
- 视觉探针从第一天就固定机位与文件名，便于对比。

### 10.2 测试自证性

**风险**
- 14/14 PASS 只证明既定契约通过；如果断言本身写错，测试会“自证正确”。
- 序列化/Telemetry 深度对抗测试仍待补（Suite 15~17）。

**新项目建议**
- 关键系统至少有一个“反向测试”（越权、缺字段、损坏存档、重复 ID）。
- 测试数据与断言分开评审；不要让实现者独自定义“正确”。

### 10.3 无头命令参数不全导致挂起

见环境部分 §15.3。

---

## 11. 内容与配置

### 11.1 `.dialogue` 外部脚本解耦

**经验**
- 对白/选项/条件/动作全部放 `Content/Narrative/Dialogues/*.dialogue`，UTF-8 无 BOM；
- 语法：`:NodeID`、`Speaker`、`Emotion`、`Text`、`Tail`、`* 选项`、`[goto]`、`[channel N]`、`[require Item]`、`[require_fact]`、`[require_truth]`、`[require_belief]`、`[stat]`、`[event]`、`[oneshot]`、`[exit]`；
- 解析为状态机，节点跃迁后整屏刷新；`end`/`[exit]` 显式恢复输入焦点与移动。

**踩过的坑**
- 早期对话逻辑写死在 HUD，事件后不刷新、选项点了不关闭、改一句台词要编译。

**新项目建议**
- 剧情/对白从第一天就外部化，C++ 只做解析与状态机。
- 选项条件不满足时 UI 隐藏，但底层 `CanChooseOption` 仍返回 false 供安全拦截。

### 11.2 多物品容器与勘验流

**经验**
- 宝箱/尸体先进入状态描述 + 勘验对话，再展开多物品容器面板；
- 容器初始化、扣减、同步打开状态都走单写者；
- 容器 ID 命名稳定（`Container_*` / `Corpse_*`），存档与事件都依赖它。

**新项目建议**
- 容器 ID 与实体 ID 分离；一个实体可以有多个容器。
- 拿取/搜刮/全部拿走都走同一套事务接口。

---

## 12. 文档与协作

### 12.1 A/B/C/Z 分类与唯一信源

**已验证做法**
- A 类人类导读：定位、架构、路线、求职；
- B 类 Agent 规约：进度看板、环境测试、源码导读、Step 规约、内容配置、战斗配置、避坑手册；
- C 类工具脚本说明；
- Z 类历史归档：只读，不得作为施工依据。
- 裁决优先级：源码/配置/资产/git > B 类 > A 类 > Z 类。

### 12.2 文档维护门禁

- 所有 `.md` UTF-8 无 BOM，首字节 `#`；
- 相对链接目标必须存在；
- 反引号内路径必须真实存在（规划项显式标注）；
- 新增/改名/归档同步更新索引；
- 每份文档带更新日期、信源等级、关联文档、修订记录。

**新项目建议**
- 先定文档分类与唯一信源，再写内容；否则后期会出现多份互相矛盾的“真相”。

---

# 第二部分：本地环境搭建与配置经验

## 13. 引擎、编译工具链与双设备

### 13.1 引擎版本与路径探测

**CausalWorld 实测**
- UE 5.6 C++ / Windows PC。
- 两台开发机：
  - Device A：工程 `E:\llmUsage\CausalWorld`，引擎 `D:\UnrealEngine\UE_5.6`，有 `EngineWire`；
  - Device B：工程 `E:\E-Download\CausalWorld`，引擎 `F:\UnrealEngine\UE_5.6`，无 `Unreal_mcp`。
- 根目录 `.bat` 按 `%UE_ENGINE_ROOT%` → `D:\UnrealEngine\UE_5.6` → `F:\UnrealEngine\UE_5.6` 顺序探测。
- 文档与脚本使用 `<ProjectRoot>` / `<UE_ENGINE_ROOT>` 占位，不写死绝对路径。

**新项目建议**
- 第一天统一 `UE_ENGINE_ROOT` 环境变量；所有脚本只读环境变量，不写死盘符。
- 如果团队多机，先约定“基线机”和“克隆机”的差异，插件/路径/凭据全部显式隔离。

### 13.2 Visual Studio / AutoSDK

**踩过的坑**
- Device B 的 VS2022 没有 `vswhere` 注册实例，UBT 找不到 MSVC。
- 解决：使用 UE 官方 AutoSDK：
  - 用户环境变量 `UE_SDKS_ROOT=E:\UE_AutoSDK`；
  - 目录联接 `VS2022\14.44.35207` 与 `DIA SDK\VS2022`；
  - 之后 UBT 全量编译 97.58s 零报错。
- MSVC `14.44.35207`、WinSDK `10.0.26100.0`。

**新项目建议**
- 安装 VS 时勾选“使用 C++ 的游戏开发”并确认 `vswhere` 可查；否则提前配 AutoSDK。
- 把“编译器版本 + WinSDK 版本 + 引擎版本”写进项目 README，避免“我这能编你那不能”。

### 13.3 编译命令与热重载

**已验证命令**
```bat
"<UE_ENGINE_ROOT>\Engine\Build\BatchFiles\Build.bat" CausalWorldEditor Win64 Development ^
  -project="<ProjectRoot>\CausalWorld.uproject" -WaitMutex -NoHotReload
```

**纪律**
- 严禁编辑器运行期间 HotReload；必须关闭编辑器后用 `-WaitMutex -NoHotReload` 干净编译，或用 `rename_dll_and_build.bat`。
- `bUseUnity = false` + Adaptive Non-Unity 会增加编译单元，需配合高性能机器与 NVMe。

**新项目建议**
- 把编译命令固化到脚本，禁止手敲参数。
- 为“编辑器是否在运行”加检测；运行中跳过编译或提示关闭。

### 13.4 UBA 与反作弊驱动冲突（编译 30 分钟卡 1/8）

**踩过的坑**
- 命令行 UBT 编译 4 个 cpp 耗时半小时，卡在 `[1/8]`；`cl.exe` CPU 时间仅 0.89s。
- 根因：
  1. UE 5.6 默认启用 UBA，通过 Detours Hook 拦截 `cl.exe`；后台反作弊驱动（如 `NeacClient`）把 UBA 注入判定为威胁，挂起 `cl.exe` 线程；
  2. 后台游戏占内存导致 UBT 按 `MemoryPerActionBytes`（默认 1.5GB/Action）把并发压到 1，单核串行 + 非 Unity 展开，编译时间指数恶化。

**解决**
- `%APPDATA%\Unreal Engine\UnrealBuildTool\BuildConfiguration.xml`：
```xml
<?xml version="1.0" encoding="utf-8" ?>
<Configuration xmlns="https://www.unrealengine.com/BuildConfiguration">
  <BuildConfiguration>
    <bAllowUBAExecutor>false</bAllowUBAExecutor>
    <MaxParallelActions>6</MaxParallelActions>
  </BuildConfiguration>
  <ParallelExecutor>
    <MemoryPerActionBytes>0</MemoryPerActionBytes>
    <ProcessorCountMultiplier>1.0</ProcessorCountMultiplier>
  </ParallelExecutor>
</Configuration>
```
- 命令行加 `-NoUBA`。
- 编译前关闭后台游戏/反作弊/重占用程序。

**新项目建议**
- 新机器第一天就检查 UBA 日志；若出现 `cl.exe` 挂起或单核降级，直接套用以上配置。
- 把“编译环境健康检查”写进 onboarding。

### 13.5 HDD/外接盘导致编译假死

**踩过的坑**
- 修改几行代码后 UBT 15~30 分钟无输出，CPU 低、磁盘 100%；`cl.exe` 等文件句柄。
- 根因：UE 5.6 的 SharedPCH 可达 2.36GB，`Intermediate` 下数万 `.obj/.json/.response` 随机读写，HDD/SATA/USB 外接盘 I/O 队列堵塞。

**解决**
```powershell
cmd /c mklink /J "<ProjectRoot>\Intermediate" "D:\CausalWorld_Build\Intermediate"
```
- 源码留在工程目录，Intermediate 与 PCH 全部跑 NVMe。
- 实测增量编译从 30 分钟降到 0.73~6 秒。

**新项目建议**
- 工程、引擎、Intermediate 至少放在 NVMe；不要把工程放外接盘或网络盘。
- 用 `mklink /J` 做目录联接时，先备份/清理旧 Intermediate。

### 13.6 双设备隔离与 `.uproject` 保护

**踩过的坑**
- Device A 的 `.uproject` 有 `AdditionalPluginDirectories`（指向 `E:/llmUsage/Unreal_mcp/plugins`）和 `EngineWire`；Device B 没有该目录。克隆机若顺手删掉声明并提交，会破坏 A 机插件加载。

**最终做法**
- 保留 `.uproject` 中 `AdditionalPluginDirectories`、`EngineWire`、`MovieRenderPipeline`、`MoviePipelineMaskRenderPass` 四项；
- `Source/CausalWorldEditor.Target.cs` 在未检测到 `EngineWire` 时条件 `DisablePlugins.Add("EngineWire")`；
- 由生成回执控制双机安全运行。

**新项目建议**
- 多机共用仓库时，把“机器相关插件/路径”放进条件编译或本地未跟踪配置，不要直接删声明。
- 新成员 onboarding 先跑“插件加载自检”。

---

## 14. 插件与 MCP（编辑器自动化）

### 14.1 EngineWire 配置

**已验证做法**
- 外部插件 EngineWire 0.6.0，位于 `<UnrealMCPRoot>/plugins/EngineWire`，通过 `.uproject` 的 `AdditionalPluginDirectories` 挂载，不复制源码进工程。
- 同时启用 `MovieRenderPipeline` 与 `MoviePipelineMaskRenderPass`，否则插件 DLL 加载失败 `GetLastError=126`。
- Streamable HTTP `http://127.0.0.1:3000/mcp`，令牌在 `Saved/MCP/capability-token`（**不得提交 git**），请求头 `X-MCP-Capability-Token`。
- Trae CN 配置写入全局 `%APPDATA%\Trae CN\User\mcp.json`（工作区 `.trae/mcp.json` 不自动生效），`command` 用绝对 `node.exe` 路径。
- 修改配置后必须新开会话，用 `control_actor.list` 验证。
- UE 5.6 兼容修复：`EngineWireGameFeaturesModule.cpp` 需补 `#include "GameFeaturePluginOperationResult.h"`；日志出现 `Native MCP server started on http://127.0.0.1:3000/mcp` 即成功。

**新项目建议**
- 把 MCP 配置视为“开发机本地环境”，不提交仓库；提供一份脱敏模板。
- 先验证 `list` 再自动化；不要在未连通时写长脚本。

### 14.2 资产删除的 `WinError 32`

**踩过的坑**
- 在文件管理器直接删 `.uasset`，编辑器持有文件句柄，报 `WinError 32 (Sharing violation)`。
- 正确做法：编辑器内 `Delete`，或用 MCP `asset.delete`（带 `consent`），先 Unload Package 再删磁盘。

**新项目建议**
- 所有资产删除/移动/重命名都走编辑器 API；禁止文件系统直操作。

---

## 15. 无头运行、Py 脚本与长任务

### 15.1 `UnrealEditor-Cmd` 缺 `-unattended` 无限挂起

**踩过的坑**
- 命令输出 `Live coding ready...` 后无限卡住。
- 根因：未带 `-unattended`，引擎仍初始化 Slate 消息泵、LiveCoding 监听与交互提示队列，主线程进入等待循环。

**纪律**
- 所有命令行 `UnrealEditor-Cmd.exe` 必须带 `-unattended -nullrhi -nosplash`；
- 全量蓝图编译用 Commandlet：
```powershell
& "UnrealEditor-Cmd.exe" "<Project.uproject>" -run=CompileAllBlueprints -unattended -nullrhi -nosplash
```
- 后台任务必须设置硬超时/监控，禁止无限挂起。

### 15.2 Python 编辑器脚本不能加 `-nullrhi`

**踩过的坑**
- 用 `-nullrhi` 跑 `bake_town_sandbox.py`，部分材质/渲染资产初始化失败。

**纪律**
- 编辑器 Python 脚本（烘焙地图、批量导入、资产整理）使用标准 RHI：
```powershell
UnrealEditor-Cmd.exe "<Project.uproject>" -ExecutePythonScript="<Script.py>" -unattended -nosplash
```
- 无头逻辑回归才用 `-nullrhi`。

### 15.3 长任务高频轮询

**踩过的坑**
- 后台编译/回归期间每隔几秒 `ps`/`manage_task` 探活，刷屏几十次，消耗 API 配额、膨胀上下文、引发接口风暴。

**铁律**
- 启动后台任务后立即结束当轮调用，等待系统异步完成通知；
- 极端情况手动检查间隔 ≥120s，连续 3 次无变化立即判定挂死并中止；
- 不要用 `sleep` 循环。

**新项目建议**
- Agent/CI 都遵守“响应式唤醒”；把这条写进团队协作规范。

---

## 16. 批处理与脚本

### 16.1 `.bat` 使用 LF 换行导致一闪而过

**踩过的坑**
- 双击 `.bat` 无反应，终端一闪而过；或报 `'招式表)' 不是内部或外部命令`。
- 根因：`cmd.exe` 按 CRLF（2 字节）计算文件指针偏移；LF（1 字节）+ 中文多字节 + 复合代码块会累积偏移，最终跳到字符中间。

**解决**
- 所有 `.bat/.cmd` 强制 CRLF；
- `.gitattributes`：
```gitattributes
*.bat text eol=crlf
*.cmd text eol=crlf
```
- 开头 `chcp 65001 >nul`；
- 异常分支 `pause`，正常路径条件 `pause`。

### 16.2 无条件 `pause` 卡死 CI/Agent

**踩过的坑**
- 脚本已跑完，但末尾 `pause` 无限等待键盘，CI/Agent 收不到退出事件，挂死数十分钟。

**解决**
```bat
if "%~1"=="-pause" pause
exit /b %ERRORLEVEL%
```
- `echo` 含 `&` 必须转义为 `^&`；
- 正确透传退出码，任一阶段失败立即 `exit /b`。

**新项目建议**
- 所有自动化脚本默认无交互；开发者双击查看时用 `-pause` 参数。
- 为脚本加“空跑/演练”模式，先验证路径与参数。

### 16.3 一键启动脚本的自动编译与焦点

**已验证做法**
- `.bat` 自动探测引擎根目录；
- 检测 `UnrealEditor.exe` 是否运行：运行中跳过离线编译，提示用编辑器热重载；
- 未运行则 `Build.bat ... -WaitMutex -NoHotReload`；
- 优先用 `UnrealEditor.exe`（GUI）启动独立窗口，避免 `-Cmd` 抢焦点；
- 失败时打印退出码并 `pause`。

**新项目建议**
- 每个可玩关卡一个启动脚本，参数固定（分辨率、地图、探针开关）。
- 脚本只做“探测 + 编译 + 启动”，不承载业务逻辑。

---

## 17. 项目配置（ini / tags / 输入 / 重定向）

### 17.1 GameplayTags 未注册导致 Ensure 假死

**踩过的坑**
- 运行时报 `Ensure` / `RequestGameplayTag` 找不到标签，引擎假死 6 秒并刷红字。
- 根因：C++ 与 `DefaultGameplayTags.ini` 注册不全；部分 `RequestGameplayTag` 未加 `bErrorIfNotFound = false`。

**最终做法**
- 在 `CausalWorld.cpp` 原生注册全量 Tags（约 148 项），`DefaultGameplayTags.ini` 同步（约 152 项）；
- 所有 `RequestGameplayTag` 补 `bErrorIfNotFound = false` 护栏；
- 覆盖 `Time.Phase.*`、`SO.Work.*`、`Act.Crime.Trespass`、`Trait.*`、`Faction.*` 等。

**新项目建议**
- 建立“标签唯一注册处”（C++ Native Tags 或 ini 二选一），启动时做标签完整性检查。
- 对外部/可缺失标签一律容错，不要用 `check`。

### 17.2 `CoreRedirects` 与蓝图重定向

**经验**
- 类/结构/枚举/属性改名必须同步：
  - `+ClassRedirects`
  - `+StructRedirects`
  - `+EnumRedirects`
  - 必要时 `+PackageRedirects`
- 重命名后重存相关蓝图/地图/蒙太奇；跑 `CompileAllBlueprints`。

**注意**
- `PackageRedirects` 对 AnimBP 内部 `FObjectImport` 的动画序列/混合空间路径不穿透；基座目录不要动。

### 17.3 输入类与键位

**经验**
- `DefaultInput.ini` 是键位唯一维护处；
- 明确使用 Legacy 还是 EnhancedInput，不要混用；
- 独立 `-game` 下必须 `FInputModeGameOnly`；
- 扫描并清除 `BaseInput.ini` 的调试键位冲突（F5 等）。

---

## 18. 版本控制与仓库卫生

**已验证 `.gitignore` 要点**
```gitignore
Binaries/
DerivedDataCache/
Intermediate/
Saved/
.vscode/
.vs/
.idea/
*.VC.db
*.opendb
*.sln
Config/aiworld_llm.json
.agents/
__pycache__/
*.py[cod]
docs_backup_pre_pivot/
```

**经验**
- `Saved/` 包含日志、截图、回归结果，不入库；但交付时可单独打包证据。
- `Config/aiworld_llm.json` 含 API Key，已被忽略；本地共享/截图时注意脱敏。
- `.gitattributes` 锁定 `.bat/.cmd` 为 CRLF；`.md` 保持 UTF-8 无 BOM。
- 大型二进制资产（`.umap/.uasset`）提交前确认 LFS 策略；CausalWorld 未用 LFS，需注意仓库体积。
- 文档备份目录（`docs_backup_pre_pivot/`）不入库，避免历史噪音。

**新项目建议**
- 第一天配好 `.gitignore` / `.gitattributes` / LFS 规则；把“密钥与本地 MCP 配置不入库”写进规范。
- 提交信息按 `feat/fix/docs/refactor/test/build` 分类，便于回溯事故。

---

## 19. 资产管线（导入、烘焙、重定向）

### 19.1 编辑器 Python 脚本

**已验证做法**
- 批量烘焙关卡：`bake_town_sandbox.py`、`bake_mirehaven_abbey.py`；
- 批量导入/重定向：`batch_import_and_retarget.py`、`import_workstation_anims.py`；
- 批量创建混合空间：`create_locomotion_blendspaces.py`；
- 资产重命名用 `unreal.EditorAssetLibrary.rename_asset()`，随后修复重定向器。

**注意**
- 脚本运行前关闭编辑器或确认无文件占用；
- 不使用 `-nullrhi`；
- 脚本执行后跑 `CompileAllBlueprints` + 双闭环。

### 19.2 外部动画接入的五道关

1. 骨架拓扑/命名/手型验收（外包规约）；
2. IK Rig / Retargeter 链与基准姿态；
3. 预览：手指伸握、脚不穿地、无漂移；
4. 批量导出 + 蒙太奇/Slot/Notify 标定；
5. 数据资产装配 + 无头回归 + 实机截图。

**新项目建议**
- 把五道关做成清单，任何外部资源不得跳关。
- 先做一条“垂直切片”（一个角色 + 一套动作 + 一把武器）跑通全链路，再批量采购。

### 19.3 模板/第三方资产隔离

**踩过的坑**
- 从外部模板导入的战斗蓝图父类指向未引入的插件，PIE 时全局扫描到未编译蓝图，弹 `Blueprint Compilation Errors` 阻断。
- 文件管理器直接删 `.uasset` 报 `WinError 32`。

**解决**
- 第三方/未使用资产统一放 `Content/_ThirdParty/<Source>_Legacy/`；
- 用编辑器或 MCP 删除；
- 核心蓝图保持 4 个健康资产（角色/NPC/GameMode/HUD）`BS_UpToDate`、0 错误。

**新项目建议**
- 建立 `_ThirdParty/` 隔离仓，禁止第三方资产散落业务目录。
- PIE 弹窗时先查“孤立模板蓝图”，不要盲目重编全部。

---

## 20. 构建产物与验收证据

**CausalWorld 实测产物**
- `Saved/CausalWorld/Regression_Summary.json`：14 个 Suite 全 true + `Status: PASS`；
- `Regression_Summary_Step2.json`：`step2_mirehaven` PASS；
- `SEAL_BENCHMARK_CERT.txt`：14/14 Checked；
- `Saved/Logs/AI_Interactions.log`：AI 请求/响应/门禁全链路；
- `Saved/Screenshots/WindowsEditor/`：`Sandbox_01~09`、`Mirehaven_01~08`（含 `06b`）。

**新项目建议**
- 约定固定的产物路径与文件名，CI/Agent 直接读取，不靠人工找。
- 截图文件名包含机位语义，便于逐张对比回归。

---

# 第三部分：症状 → 根因 → 处置 速查表

| 症状 | 最可能根因 | 处置 | 来源 |
|---|---|---|---|
| 按键一次触发两次 | `BindAction` + `BindKey` 同键位 | 单通道 + 60ms 去抖 + 日志断言 | 07 §3.29 |
| PIE 正常，独立 `-game` WASD 失灵 | EnhancedInput 拦截 Legacy / 焦点 / 键位冲突 | 统一输入栈 + `FInputModeGameOnly` + 检查映射 | 07 §3.35 |
| F5 变全绿 | 引擎 `DebugExecBindings` | 覆盖/清除 + 改用暂停菜单 | 07 §3.22 |
| 编译卡 `[1/8]` 半小时 | UBA 与反作弊冲突 / 内存单核降级 | 关 UBA + `MemoryPerActionBytes=0` + 关后台游戏 | 07 §3.18 |
| 编译 15~30 分钟无输出 | HDD/外接盘 I/O | `mklink /J Intermediate` 到 NVMe | 07 §3.23 |
| 无头命令无限挂起 | 缺 `-unattended` | 加 `-unattended -nullrhi -nosplash` | 07 §3.32 |
| 双击 `.bat` 一闪而过 | LF 换行 / 中文 / `&` 未转义 | CRLF + `chcp 65001` + `^&` | 07 §3.34 |
| CI 收不到脚本退出 | 末尾无条件 `pause` | 条件 `pause` + `exit /b` | 07 §3.17 |
| 角色半身入土 / 道具浮空 | Z 贴合错误 | 道具 +15cm；NPC +胶囊半高 | 07 §3.20 |
| 站立陷地 | 地面 `NoCollision` | 地面 `BlockAll` | 01 v16 |
| 多个同名 NPC | Alt+拖拽复制未改 ID | 脚本清洗 + 注册断言 | 07 §3.25 |
| 死亡 NPC 仍显示对话 | 未分流活体/遗体 | Corpse 容器 + 交互分流 | 07 §3.24 |
| 武器变细针/隐形 | 插槽与数据资产缩放二次相乘 | `RelativeScale=1` + 插槽唯一权威 | 06 §2.6 |
| 攻击滑步/飞踢锁脚 | 根运动 + FootIK + 转向互搏 | 关根运动 + `IgnoreRootMotion` + 代码位移 | 07 §3.30 |
| 战技判定留在拳头 | `AttackType` 硬编码 | `bIsKickAttack` + `CustomTraceSockets` + 多级识别 | 07 §3.36 |
| 命中世界冻结 1.6s | 全局 Time Dilation | 局部 `CustomTimeDilation` + 真实时间计时器 | 07 §3.28 |
| 动画 45° 倾斜、脚钉原点 | Mixamo 缺 IK 曲线 + FootIK | Bypass ControlRig / Slot 后置 | 07 §3.39 |
| 潜行循环闪现 | `pelvis` 水平位移未剥离 | 重烘焙剥离 + 校准 Z | 01 v16/v17 |
| 蹲下抽搐/悬空 | 胶囊半高瞬变无补偿 | 原生 Crouch + 过渡 + Z 补偿 | 07 §3.40 |
| 太空步滑步 | 移速与动画步频脱节 | Walk 200 / Jog 480 / Sneak 212 | 07 §3.41 |
| 资产改名后 AnimBP 报红 | 磁盘改名 / 基座目录移动 | 编辑器改名 + Fix Up Redirectors | 07 §3.33/§3.38 |
| PIE 弹 Blueprint Compilation Errors | 孤立模板蓝图父类丢失 | `_ThirdParty` 隔离 + 编辑器删除 | 07 §3.27 |
| CDO 指针为空、按键无响应 | 重定向后 CDO 存 None | `FindComponentByClass` 自愈 + 重存蓝图 | 07 §3.31 |
| 存档 50MB、存读卡顿 | 全量序列化 | Delta Save | 07 §3.04 |
| 存档损坏读档崩溃 | 单槽直接覆盖 | `.tmp → .bak → 原子替换` + FIFO | 07 §3.26 |
| 读档后 NPC 打不动 | 复活未同步世界状态 | 单写者同步死亡名单/生命 | 代码评审 P1-1 |
| 读档后证据链失效 | 语义元组未序列化 | Export/Import 对称补齐 | 代码评审 P0-2 |
| 防 S/L 失效 | 种子硬编码/不还原/含筹码 | 三元组种子 + 字符串存取 | 07 §3.13 / P0-1/P0-4 |
| 标签 Ensure 假死 | Tags 未注册/未容错 | 全量注册 + `bErrorIfNotFound=false` | 01 v14/M1-8 |
| 对话事件后不刷新/关不掉 | UI 与状态机耦合 | Step 状态机 + 整屏刷新 + 显式退出 | 07 §3.21 |
| 台词矩阵 7560 条 | 整句查表笛卡尔积 | A+B+C 正交 + 实体/事实双轨 | 07 §3.05/§3.16 |
| AI 台词剧透/矛盾 | Stage 1 预先生成台词 | 二段式：仅 7-Slot → 门禁 → 润色 | 04 §6.1 |
| 主线程卡顿/死锁 | `FEvent->Wait` | 全异步 + 沉思遮掩 + Cancel | 07 §3.15 |
| NPC 撞墙/抽搐 | LLM 输出物理动作/坐标 | 只输出抽象决策 + 原生 BT | 07 §3.1 |
| 端侧 0.5B 超时百倍 | 无 KV Cache / 分词器未扩展 | 重导出 KV Cache + 词表扩展 | 07 §3.7/§3.12 |
| 训练机段错误 | VTune 内核模块冲突 | 永久拉黑 VTune | 07 §3.9 |
| W4 门禁大面积 FAIL | 构造金标 Bug | 教师盲标仲裁 | 07 §3.10 |
| 伪证漏检 | 长尾对抗样本不足 | 负例增补 + 契约感知动态门禁 | 07 §3.11 |

---

# 第四部分：新项目开工检查清单

## A. 环境（Day 1）

- [ ] 引擎版本、路径、`UE_ENGINE_ROOT` 统一
- [ ] VS2022 + MSVC + WinSDK 验证；必要时配 `UE_SDKS_ROOT` AutoSDK
- [ ] 工程/引擎/Intermediate 全部 NVMe
- [ ] `BuildConfiguration.xml`：关 UBA、`MemoryPerActionBytes=0`、合理并发
- [ ] 编译命令脚本化（`-WaitMutex -NoHotReload`）
- [ ] `.gitignore` / `.gitattributes` / LFS 策略
- [ ] 密钥、MCP 配置、本地路径不入库
- [ ] `.bat` CRLF + `chcp 65001` + 条件 `pause` + 退出码
- [ ] 无头命令模板：`-unattended -nullrhi -nosplash`
- [ ] Python 编辑器脚本模板：不加 `-nullrhi`

## B. 项目配置

- [ ] 输入栈二选一（Legacy / EnhancedInput），键位唯一维护处
- [ ] `FInputModeGameOnly` + 鼠标隐藏
- [ ] 清除 `BaseInput.ini` 调试键位冲突
- [ ] GameplayTags 唯一注册处 + 容错
- [ ] `CoreRedirects` 规范 + 资产重命名流程
- [ ] 蓝图健康基线（角色/NPC/GameMode/HUD）

## C. 架构

- [ ] 一类一对 `.h/.cpp`，组件/子系统/函数库职责边界
- [ ] 单写者 + 事件总线 + 唯一真相源
- [ ] 增量存档 + 原子写入 + 校验 + 版本兼容
- [ ] 确定性随机种子设计
- [ ] UI 不承载业务逻辑；模态统一入口
- [ ] AI 只输出决策，不输出物理动作/坐标
- [ ] 提案 → 门禁 → 单写者 → 事件 → 表现 唯一链路
- [ ] 无 AI 也能玩的确定性兜底

## D. 关卡与资产

- [ ] 静态入图 + Find-Or-Spawn
- [ ] 地面 `BlockAll` + Z 贴合工具函数
- [ ] 唯一 ID + 注册断言 + 克隆清洗脚本
- [ ] 导航 `Runtime Generation = Dynamic`
- [ ] 外部资产 `_ThirdParty` 隔离
- [ ] 官方 Mannequins 目录不可动
- [ ] 动画重定向：先建链 → 对齐 → Translation=None → 预览 → 导出
- [ ] 绑定姿势手型平直；掌骨/末端骨注明
- [ ] IK 旁路与根运动策略先定
- [ ] 武器插槽唯一权威 + `RelativeScale=1`

## E. 测试与交付

- [ ] 最小无头回归框架（≥3 Suite）
- [ ] 每个系统补 Suite；关键系统有反向测试
- [ ] 固定机位视觉探针 + 文件命名规范
- [ ] 回归产物固定路径（JSON/CERT/日志/截图）
- [ ] 双闭环门禁：无头 + 截图
- [ ] 文档分类、唯一信源、更新日期、修订记录
- [ ] 提交前：无 BOM、链接存在、路径存在、索引同步

---

## 附录：主要来源

| 主题 | CausalWorld 文档 |
|---|---|
| 41 项事故复盘、资产命名 | `docs/B_工程规约/07_UE5工程避坑手册.md` |
| 构建、双设备、双闭环、长任务 | `docs/B_工程规约/02_环境构建与自动化测试规约.md` |
| 源码架构、模块职责 | `docs/B_工程规约/03_C++源码架构与模块导读.md` |
| Step 2 7-Slot、门禁、两拍、修道院 | `docs/B_工程规约/04_Step2_黑盐修道院与7Slot规约.md` |
| 关卡、Find-Or-Spawn、对话 DSL | `docs/B_工程规约/05_关卡内容与对话脚本配置指南.md` |
| 战斗手感、判定、武器、移速 | `docs/B_工程规约/06_类魂战斗与纯徒手配置指南.md` |
| 进度、决策日志、废弃事项 | `docs/B_工程规约/01_研发状态与交接看板.md` |
| 重定向原理与故障矩阵 | `docs/B_工程规约/专项_动画与外包规约/骨骼动画重定向通用指南.md` |
| Mixamo→Manny 实操 | `docs/B_工程规约/专项_动画与外包规约/YBot到Manny重定向指南.md` |
| 外包交付验收 | `docs/B_工程规约/专项_动画与外包规约/动画资源委托与交接规约.md` |
| 历史代码评审缺陷 | `docs/Z_历史归档/03_已完结工程过程稿/代码评审快速修复清单.md` |
| 历史架构与决策 | `docs/Z_历史归档/03_已完结工程过程稿/技术现状与规划交接审议报告.md` |

> **使用建议**：新项目启动会先过“第 0 章 12 条铁律 + 第四部分检查清单”；开发中遇到具体症状查“第三部分速查表”；需要深入原理再回 CausalWorld 对应文档。
