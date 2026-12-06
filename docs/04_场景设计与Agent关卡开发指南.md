# 04 场景设计与 Agent 关卡开发指南

> **状态**：`规范已落地（L_VS_DockyardGate 按本规范产出并验收通过）` | **配套避坑**：[05_工程规范与避坑检查清单.md](05_工程规范与避坑检查清单.md) | **验收规格**：[06_里程碑Roadmap与Agent分发规约.md](06_里程碑Roadmap与Agent分发规约.md)

> **核心目的**：让负责关卡开发的下级 Agent 能够脱离手工瞎摆，通过 **标准化空间度量 + Editor Python 自动化烘焙脚本 + 静态入图/Find-Or-Spawn + 一致性巡检 + 固定机位视觉探针**，可重复、零浮空、零穿墙地交付兼顾 **NavMesh 自由探索** 与 **150cm 立体网格战斗** 的 CRPG 关卡。

---

## 1. CRPG 场景空间与战术度量标准

为保证美术白盒/静态网格与 `TCGrid` 逻辑格、`UTCTacticalVisionService` 掩体视线、以及 `NavMesh` 探索完美咬合，所有关卡几何必须遵循以下硬尺寸基准：

| 空间要素 | 强制尺寸 / 对齐规则 | 设计与工程依据 |
|---|---|---|
| **基准格网对齐** | 全局以 `(0, 0, 0)` 为基准点，主要地板、墙体、掩体、门洞边缘全部对齐 **`150 cm`（5ft）整数倍** | 确保视觉地面边缘与 `TCGrid`（150cm）格线 1:1 吻合，避免半格穿插或站位悬空 |
| **高差层级（Elevation）** | • 无惩罚跨步：`<= 60 cm`<br>• 翻越/陡坡：`60 cm < ΔZ <= 150 cm`<br>• **标准高台（High Ground）**：`+200 cm`（触发 `+2` 远程高地加值）<br>• **标准二层楼面/摔落阶梯**：`+300 cm`（10ft，跌落 `1d6` 伤）<br>• **多层重叠净空**：上下两层可站面间距 **`>= 220 cm`** | 让高低差成为真正可计算的战术博弈维度，并防止多层角色胶囊碰撞冲突 |
| **掩体尺寸（Cover）** | • **半身掩体（Half Cover, +2 AC）**：高度 `95 ~ 110 cm`（木箱/矮墙），占据整格或置于格边界<br>• **四分之三掩体（ThreeQuarters, +5 AC）**：高度 `145 ~ 165 cm`（石柱/叠箱）<br>• **全掩体（Total Cover）**：高度 **`>= 220 cm`**（砖墙/集装箱） | 与人物站立胸口（`90cm`）/头部（`150cm`）多点 LOS 射线采样高度精确匹配 |
| **通道、楼梯与门洞** | • 通行走廊净宽 **`>= 150 cm`**（单人战线）或 **`>= 300 cm`**（双人并排/避免吸格死锁）<br>• 楼梯/斜坡倾角 **`<= 38°`**，宽 `>= 150 cm`；⏳ `ATCGridLinkActor` 为 M5 规划项（当前用 45cm 台阶让 NavMesh 直接连通） | 既保证 `NavMesh` 平滑上楼，又保证战斗时明确可跳/可爬格连接 |
| **俯视角遮挡处理** | 室内或屋檐上方的建筑构件必须挂载 **`UTCCameraFadeComponent` / `Tag: CameraOccludeFade`**（⏳ M5 规划项，当前白盒无屋顶） | 防止等轴俯视角摄像机（Pitch `-45°~-60°`）拉高时被屋顶彻底遮死画面 |
| **多人联机出生点** | 每张可玩关卡放置 **4 个 `PlayerStart`**（Tag `CoopStart_0~3`），两两中心距 **`>= 165 cm`** | 支持 1–4 名 Co-op 玩家及开局小队扇形站位，开局不叠人 |

---

## 2. 关卡组织铁律：静态入图 + `Find-Or-Spawn`

1. **禁止运行时清空并代码硬编码重造全图**：
   * 所有地形、平台、门、容器、触发器、静态光源、固定 NPC 均必须**真实存在于 `.umap` 关卡资产中**（保证编辑器所见即所得、光照和 NavMesh 可离线检查）。
2. **`BeginPlay` 绑定与水合流（`UTCSceneSetupSubsystem`）**：
   * 关卡载入后，`UTCSceneSetupSubsystem` 按唯一 `EntityId` 扫描关卡中已有的 `ATCCharacterBase` / `ATCInteractableActor` / `ATCDoorActor`：
     * 命中则直接沿用其编辑态 Transform 与属性模板，仅回灌存档/持久化状态（如已开过的门直接保持开启、已阵亡 NPC 自动切换为可搜刮 `Corpse_<EntityId>`）；
     * 若运行在纯代码构造的最小无头单元测试空世界（无 `.umap` 静态实例），才走 `Find-Or-Spawn` 兜底动态生成。
3. **唯一 ID 与复制防呆**：
   * 任何场景实体的 `EntityId` 与 `DeterministicGuid` 在同一关卡中绝对唯一；`BeginPlay` 时做重复 ID 注册断言（禁止编辑器 `Alt + 拖拽` 复制后忘记改 ID 导致幽灵克隆）。

---

## 3. Agent 自动化关卡开发工作流（Editor Python 烘焙流水线）

AI Agent 不应依赖纯鼠标手摆关卡，而应采用 **“声明式数据 + 可重复执行的 Editor Python 脚本（`Scripts/Levels/bake_<map>.py`）”** 来创建与迭代 `.umap`：

### 3.1 大纲（World Outliner）强制 6 层目录结构
所有脚本生成的关卡 Actor 必须按 `Actor.set_folder_path(...)` 归入以下 6 个标准层级：

```text
World Outliner (L_<AreaName>.umap)
├── 00_Terrain_And_Floors      # 主地面、街道铺装 (CollisionPreset = BlockAll / WorldStatic)
├── 01_Elevation_And_Links     # 高台、楼梯、斜坡、桥梁、ATCGridLinkActor
├── 02_Cover_And_Destructibles # 半掩体箱、全掩体墙、可破坏油桶/木门 (配 ECC_TC_CombatLOS)
├── 03_Volumes_And_Lighting    # NavMeshBoundsVolume(Dynamic), ATCGridVolume(150cm对齐), ATCDifficultTerrainZone(泥泞/积水), EncounterZones, 灯光/PostProcess
├── 04_Gameplay_Entities       # 4x PlayerStart, NPCs, Containers, Doors, ATCExitZone(出口结算) (全部强制 Z 贴合与唯一 EntityId)
└── 05_Probe_Cameras           # 固定验收机位 ACameraActor (命名 Probe_01_* ~ Probe_07_*)
```

**两类"无语义碰撞"的体积一定要分清（2026-12-06）**：

| Actor | 放哪层 | 碰撞 / 导航 | 作用 |
|---|---|---|---|
| `ATCGridVolume` | `03_Volumes_And_Lighting` | 盒体 `NoCollision` | 声明"这块要烘成 150cm 战斗网格"，`bAutoBuildOnBeginPlay` 时程序化烘焙 |
| `ATCDifficultTerrainZone` | `03_Volumes_And_Lighting` | 盒体 `NoCollision` + `SetCanEverAffectNavigation(false)` | 声明"这块是泥泞/积水"，落在其中的格 `bDifficultTerrain=true`，寻路进入代价 ×2 |
| 可视地表（水片/泥面） | `00_Terrain_And_Floors` | `NoCollision` 薄片（4cm 即可） | 只负责"看起来踩进去了"；**不要**给碰撞，否则会被烘焙当成新的站立面或障碍 |

> 摆放顺序：先地面 → 再可视地表 → 再语义区。区与格是"世界空间盒体 → 反查归属格"的关系，**不需要也不允许**在脚本里枚举格坐标；改尺寸只需改盒体，重烘后自动跟随（当前 `L_VS_DockyardGate` 为 9 格困难地形，总格数仍 200）。

### 3.2 Agent 编写 `bake_<map>.py` 必须遵守的 8 条硬规范
1. **命令行严禁带 `-nullrhi`**：
   ```powershell
   & "$env:UE_ENGINE_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "<ProjectRoot>\TheChiBaCity.uproject" -ExecutePythonScript="<ProjectRoot>\Scripts\Levels\bake_vs_dockyard.py" -unattended -nosplash
   ```
   *(若误加 `-nullrhi`，会导致材质、灯光贴图和部分 StaticMesh 初始化失败！)*
2. **先清后建、幂等可重跑**：脚本开头按 Tag/Folder 清理旧的程序化摆放 Actor（或加载基础模板图再增量替换），保证连跑 10 次生成完全一致的 `.umap`。
   * **实现口径（实测）**：已存在的关卡用 `load_level` + 遍历 `get_all_level_actors` + `destroy_actor` 清空后重建；**严禁 `delete_asset` 当前打开的地图**（会触发 `LevelInstanceSubsystem::OnAssetsPreDelete` 空指针崩溃）。
   * 工程类在 Python 中用 `unreal.load_class(None, "/Script/TCInteraction.TCInteractableActor")` 获取，不要依赖 `unreal.ATCInteractableActor` 模块属性（不可靠）。
3. **地面与碰撞设置**：所有地面构件强制设 `BlockAll`；对不可行走的装饰柱/低矮杂物明确标记碰撞通道，防止角色脚底踩空或视线射线漏穿。
4. **统一 Z 贴合公式（禁止手填估算 Z 值）**：
   * 烘焙脚本统一从预置点上方往下做 `LineTraceSingle` 打中地面 `ImpactPoint.Z`，并按 **pivot 位置**决定偏移：
     * **可拾取物品 / 小道具**（中心 pivot）：`FinalZ = ImpactPoint.Z + 15.0`
     * **角色 / NPC**（胶囊中心 pivot）：`FinalZ = ImpactPoint.Z + CapsuleHalfHeight + 2cm`（标准 `96 + 2 = 98`）
     * **容器 / 油桶 / 门框**（**方块与圆柱默认都是中心 pivot**）：`FinalZ = ImpactPoint.Z + (ScaleZ × 100) / 2`
       * ⚠️ 实测坑：按"底部锚点"直接放在 `ImpactPoint.Z` 会让门/箱/桶**半截入土**（曾导致油桶陷地 55cm、侧门陷地 110cm）。
   * 统一入口：`UTCTerrainLibrary::SnapCharacterToGround(World, Loc, HalfHeight)` / `SnapBaseToGround(World, Loc)`（内部对编辑器世界做回退，Python 传 `None` 即可）。
5. **自动化生成 `EntityId` 与 `Guid`**：脚本为每个实体按 `<Type>_<MapCode>_<Index>` 生成稳定 ID，并写入确定性 `Guid`（由 ID 字符串做确定性哈希，确保重跑脚本不改变存档兼容性！）。
6. **自动保存与导航口径**：
   * 脚本结尾调用 `unreal.LevelEditorSubsystem.save_current_level()` 保存 `.umap`。
   * **不在脚本里 `BuildPaths`**：项目 `NavMesh` 为 `Runtime Generation = Dynamic`，运行时按 `NavMeshBoundsVolume` 自动生成；
     战斗网格由 `ATCGridVolume::BeginPlay` 现场向下射线烘焙（实测 `L_VS_DockyardGate` 得 **200** 格，2026-12-03；格数随几何变化，以运行日志 `[Grid] 烘焙单元 N 个` 为准）。
7. **灯光与曝光基线（白盒，`bake_vs_dockyard.py` 为唯一口径）**：方向光必须 `Mobility = Movable`（不烘焙光照贴图），`Intensity = 4.5 lux`（超出会自动曝光钳制导致全白）；
   朝向用**逐字段赋值** `pitch=-50 / yaw=35 / roll=0`；配 `SkyAtmosphere` + `SkyLight(0.65, 实时捕获)` + `ExponentialHeightFog` + 无界 `PostProcessVolume(AutoExposureBias=-1.6)`；
   地面/掩体用 `WorldGridMaterial` 灰色网格便于判读。
8. **角色站位不得污染网格可通行性**：`UTCGridSubsystem` 在 `BeginPlay` 现场烘焙格子并逐格判定 `bWalkable`，此刻小队角色正站在关卡里。
   该判定只认 **`WorldStatic` / `WorldDynamic`** 对象类型（`OverlapMultiByObjectType`），**禁止**用 `ECC_WorldStatic` 通道做重叠测试 —— 否则每个角色的胶囊会被当成障碍，把自身与相邻格永久判死。
   关卡摆放时同理：不要把 `PlayerStart` / 静态角色压在掩体半格内，否则该格会被正确判为不可走。

### 3.3 正方形网格下的场景搭建契约（2026-12-06 实测后固化）

> 背景：`L_VS_DockyardGate` 曾出现「楼梯格子覆盖错乱」「箱子附近一大片走不了的空地」「出口进不去」三类现象。
> 用 `-TCGridAudit` 导出逐格数据（`Saved/GridAudit.csv`）定位后，根因全部是**摆放坐标与 150cm 网格不同拍**，不是寻路 bug。
> 修正前：200 格里 28 格不可走（箱子压界各吃 4 格、楼梯 4 级只落到 2 个格心、出口触发盒自挡 2 格）；
> 修正后：200 格 / **192 可走 / 8 不可走**（1 掩体=1 格），楼梯四阶各 2 格。

**契约一：一格一物（占格物对齐格心）**
- 规则：凡会挡角色的道具（箱/桶/柱/掩体），足迹 **≤ 150×150cm**，中心 **必须落在格心**（`X=(n+0.5)*150`，脚本用 `snap_cell_center()`）。
- 原因：可通行判定用「格心 ±60cm」探测盒。120cm 的箱子若压在**格线**上，距四个格心都只有 75cm，探测盒会同时盖住 2×2 个格心 → 一个箱子判死 4 格。
- 反例：旧 `Cover_Half` 在 `(-300,±450)`（正好是格线交点）→ 每箱 4 格；改为 `(-225,±525)`（格心）→ 每箱 1 格。

**契约二：只有地形/建筑面能生成战斗格**
- 道具一律打 `TCNoWalkSurface` 标签。烘焙射线会忽略这些 Actor（`Params.AddIgnoredActor`），它们脚下那格由重叠查询判为不可走；**道具顶面不会变成可站立格**。
- ⚠️ 不要只在命中回调里 `continue` 跳过道具：`LineTraceMultiByChannel` **遇到第一个 blocking hit 就结束**，跳过道具顶面会让射线提前终止，箱子底下那格直接**消失**（实测少 8 格、掩体位置成空洞），而不是变成不可走。

**契约三：楼梯一格一阶**
- 踏步进深 **150cm**（对齐格心），阶高 **≤ 60cm**（`MaxStepUpCm`，可直接跨步，不产生爬坡附加代价），台阶宽度按格取整（2 格 = 300cm）。
- 反例：旧台阶 60cm 宽 × 4 级（`X=390/450/510/570`），与 150cm 格不同拍 → 只有 2 个踏面落在格心（Z=45/135），Z=90/180 在格子世界里不存在，且台阶自身还把邻格烘死。
- 正例：踏面 150cm，中心 `75/225/375/525`，阶高 `45/90/135/180` → 每阶恰好 2 格（Y 向 2 列），第 4 阶与高台 `200cm` 只差 20cm。

**契约四：墙体厚度不要跨格心**
- 薄墙（40cm）压在格线上时，两侧各一列都会被探测盒蹭到 → 一堵墙判死 2 列。墙厚取 **≤150cm 且中心对齐格心**（推荐 120cm，整列判死），长边按 150 取整。
- 全掩体墙同时提供 LOS 掩体，视觉厚度也更像"石砌隔墙"。

**契约五：触发器/体积永不参与可通行性**
- 出口区、遭遇区等**纯触发体积**必须 `CollisionEnabled = QueryOnly` + 对 `Pawn` **Overlap**（不得 Block）。
- 代码侧已按「对 `ECC_Pawn` 是否为 `ECR_Block`」过滤阻挡源；即便如此，**新加的触发器仍应遵守此条**，否则会重演「出口把自己脚下 2 格烘死、永远进不去」。

**自检通道**：`UnrealEditor-Cmd.exe <uproject> -game -nullrhi -unattended -nosplash -stdout -TCGridAudit`，跑完读 `Saved/GridAudit.csv`
（每格 `X,Y,Layer,FloorZ,Walkable,Difficult,Occupant,Blockers`）。验收口径：**不可走格数量应≈占格道具数量**（1 物 1 格），出现"一物 4 格"或"空洞"即为摆放未对齐。

---

## 4. 关卡开发完毕的四道强制验收门禁

关卡开发 Agent 完成 `.umap` 制作与修改后，必须按顺序通过以下四关才可报交付：

1. **拓扑与引用巡检（`TheChiBaCityEditor` + `Scripts/Levels/audit_scene.py`）**：
   * 几何巡检脚本检查：实体落地贴合（±6cm）、掩体分级高度、探针机位取景（前方 4000cm 内物体数）、掩体包围盒穿插；
   * 编辑器命令 `TC.EditorAudit` 检查：`EntityId` 唯一性与空 ID；
   * 全关卡 `EntityId` / `Guid` 无重复；
   * 全部地面无 `NoCollision` 漏洞；
   * **`Grid ↔ NavMesh` 一致性通过**：`TCGrid` 全部可通行格中心点均位于有效 `NavMesh` 内（误差 `< 25cm`），楼梯连接处上下层 `GridLink` 双向可达；
   * 角色已接入 `SKM_Manny_Simple` / `SKM_Quinn_Simple` + `ABP_Unarmed`（阵营分色由动态材质实例处理），潜行时切 `ABP_Crouch`；`PlaceholderMesh` 仅在骨骼网格加载失败时兜底显示，0 悬空/陷地；禁止改动受保护骨架资产。
   * 关卡依赖资产必须入库：`Content/Characters/Mannequins`、`Content/StarterContent`、`Content/Combat/Animations/Crouch`、`Content/Maps/*.umap`（二进制走 Git LFS）；否则他人检出后网格/掩体/LOS 全部缺失。
2. **全量蓝图编译**：
   ```powershell
   & "$env:UE_ENGINE_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "<ProjectRoot>\TheChiBaCity.uproject" -run=CompileAllBlueprints -unattended -nullrhi -nosplash
   ```
3. **无头逻辑回归验证（`-nullrhi`）**：
   * 加载该关卡运行无头回归（验证 `NavMesh -> Grid` 吸格防穿墙、高低差寻路、LOS 掩体分级、容器/门禁多动词、联机 2 人出生点）。
4. **固定机位视觉探针截图验收**：
   * 命令：`Run_Visual_Probes.bat`（内部 `-TCVisualProbes -TCSceneCapture`）；截图落盘 `Saved/Screenshots/<Map>/Probe_01~06.png` 后自动退出。
   * **通道说明**：引擎视口截图（`FScreenshotRequest` / `take_high_res_screenshot`）在无交互桌面会返回全黑或纯绿，故改用
     `SceneCapture2D → RenderTexture → PNG`（手动曝光 `bias=10.8` 便于判读）；加 `-TCWorldExposure` 可切换为世界自动曝光（等价玩家所见）。
   * **自动校验**：每张图打印平均亮度；固定曝光正常 `150~200`（StarterContent 石板地面偏亮）、世界曝光 `59~90`、全黑约 `1`、过曝 `>240` —— 越界即视为探针失败。
   * **人工核验**：无半身入土、无浮空道具、高台楼梯连接合理、机位不怼墙/不朝空处、UI 不重叠。
