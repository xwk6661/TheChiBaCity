# 04 场景设计与 Agent 关卡开发指南

> **状态**：`规划态（关卡开发规范）` | **配套避坑**：[05_工程规范与避坑检查清单.md](05_工程规范与避坑检查清单.md) | **验收规格**：[06_里程碑Roadmap与Agent分发规约.md](06_里程碑Roadmap与Agent分发规约.md)

> **核心目的**：让负责关卡开发的下级 Agent 能够脱离手工瞎摆，通过 **标准化空间度量 + Editor Python 自动化烘焙脚本 + 静态入图/Find-Or-Spawn + 一致性巡检 + 固定机位视觉探针**，可重复、零浮空、零穿墙地交付兼顾 **NavMesh 自由探索** 与 **150cm 立体网格战斗** 的 CRPG 关卡。

---

## 1. CRPG 场景空间与战术度量标准

为保证美术白盒/静态网格与 `TCGrid` 逻辑格、`UTCTacticalVisionService` 掩体视线、以及 `NavMesh` 探索完美咬合，所有关卡几何必须遵循以下硬尺寸基准：

| 空间要素 | 强制尺寸 / 对齐规则 | 设计与工程依据 |
|---|---|---|
| **基准格网对齐** | 全局以 `(0, 0, 0)` 为基准点，主要地板、墙体、掩体、门洞边缘全部对齐 **`150 cm`（5ft）整数倍** | 确保视觉地面边缘与 `TCGrid`（150cm）格线 1:1 吻合，避免半格穿插或站位悬空 |
| **高差层级（Elevation）** | • 无惩罚跨步：`<= 60 cm`<br>• 翻越/陡坡：`60 cm < ΔZ <= 150 cm`<br>• **标准高台（High Ground）**：`+200 cm`（触发 `+2` 远程高地加值）<br>• **标准二层楼面/摔落阶梯**：`+300 cm`（10ft，跌落 `1d6` 伤）<br>• **多层重叠净空**：上下两层可站面间距 **`>= 220 cm`** | 让高低差成为真正可计算的战术博弈维度，并防止多层角色胶囊碰撞冲突 |
| **掩体尺寸（Cover）** | • **半身掩体（Half Cover, +2 AC）**：高度 `95 ~ 110 cm`（木箱/矮墙），占据整格或置于格边界<br>• **四分之三掩体（ThreeQuarters, +5 AC）**：高度 `145 ~ 165 cm`（石柱/叠箱）<br>• **全掩体（Total Cover）**：高度 **`>= 220 cm`**（砖墙/集装箱） | 与人物站立胸口（`90cm`）/头部（`150cm`）多点 LOS 射线采样高度精确匹配 |
| **通道、楼梯与门洞** | • 通行走廊净宽 **`>= 150 cm`**（单人战线）或 **`>= 300 cm`**（双人并排/避免吸格死锁）<br>• 楼梯/斜坡倾角 **`<= 38°`**，宽 `>= 150 cm`，并在两端放置 `ATCGridLinkActor` | 既保证 `NavMesh` 平滑上楼，又保证战斗时明确可跳/可爬格连接 |
| **俯视角遮挡处理** | 室内或屋檐上方的建筑构件必须挂载 **`UTCCameraFadeComponent` / `Tag: CameraOccludeFade`** | 防止等轴俯视角摄像机（Pitch `-45°~-60°`）拉高时被屋顶彻底遮死画面 |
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
├── 03_Volumes_And_Lighting    # NavMeshBoundsVolume(Dynamic), ATCGridVolume(150cm对齐), EncounterZones, 灯光/PostProcess
├── 04_Gameplay_Entities       # 4x PlayerStart, NPCs, Containers, Doors (全部强制 Z 贴合与唯一 EntityId)
└── 05_Probe_Cameras           # 固定验收机位 ACameraActor (命名 Probe_01_* ~ Probe_06_*)
```

### 3.2 Agent 编写 `bake_<map>.py` 必须遵守的 6 条硬规范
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
   * 烘焙脚本统一从预置点上方往下做 `LineTraceSingle` 打中地面 `ImpactPoint.Z`：
     * **可拾取物品 / 小道具**：`FinalZ = ImpactPoint.Z + 15.0`
     * **角色 / NPC**：`FinalZ = ImpactPoint.Z + CapsuleHalfHeight`（如标准 Mannequin `96.0f + 2cm 余量 = 98.0f`）
     * **容器 / 油桶 / 门框**：按底部 Pivot 锚点严格落于 `ImpactPoint.Z`
5. **自动化生成 `EntityId` 与 `Guid`**：脚本为每个实体按 `<Type>_<MapCode>_<Index>` 生成稳定 ID，并写入确定性 `Guid`（由 ID 字符串做确定性哈希，确保重跑脚本不改变存档兼容性！）。
6. **自动保存与构建导航**：脚本结尾调用 `unreal.EditorLevelLibrary.save_current_level()`，并触发 `BuildPaths` 重建 `NavMesh` 及导出/校验 `ATCGridVolume` 静态格数据。

---

## 4. 关卡开发完毕的四道强制验收门禁

关卡开发 Agent 完成 `.umap` 制作与修改后，必须按顺序通过以下四关才可报交付：

1. **拓扑与引用巡检（`TheChiBaCityEditor` + `Scripts/Levels/audit_scene.py`）**：
   * 几何巡检脚本检查：实体落地贴合（±6cm）、掩体分级高度、探针机位取景（前方 4000cm 内物体数）、掩体包围盒穿插；
   * 编辑器命令 `TC.EditorAudit` 检查：`EntityId` 唯一性与空 ID；
   * 全关卡 `EntityId` / `Guid` 无重复；
   * 全部地面无 `NoCollision` 漏洞；
   * **`Grid ↔ NavMesh` 一致性通过**：`TCGrid` 全部可通行格中心点均位于有效 `NavMesh` 内（误差 `< 25cm`），楼梯连接处上下层 `GridLink` 双向可达；
   * 所有 `ATCPartyCharacter` / `ATCNPCCharacter` 使用官方受保护骨架基座（`Content/Characters/Mannequins/`）或合规重定向资产，0 悬空/陷地。
2. **全量蓝图编译**：
   ```powershell
   & "$env:UE_ENGINE_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "<ProjectRoot>\TheChiBaCity.uproject" -run=CompileAllBlueprints -unattended -nullrhi -nosplash
   ```
3. **无头逻辑回归验证（`-nullrhi`）**：
   * 加载该关卡运行无头回归（验证 `NavMesh -> Grid` 吸格防穿墙、高低差寻路、LOS 掩体分级、容器/门禁多动词、联机 2 人出生点）。
4. **固定机位视觉探针人工/自动截图验收**：
   * 通过 `05_Probe_Cameras` 中预设机位自动截图落盘 `Saved/Screenshots/<Map>/Probe_01~06.png` 并自动退出，逐张核查：**无半身入土、无浮空道具、高台楼梯连接合理、屋顶透明不遮挡、UI 不重叠**。
