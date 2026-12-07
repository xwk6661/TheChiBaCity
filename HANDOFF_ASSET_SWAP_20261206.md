# 资产全量替换 — 进度交接（2026-12-06 晚，已更新）

> 任务：基于 `E:\llmUsage\DevAsset`（Mixamo 角色/动画 + CausalWorld 中世纪环境包）全面替换
> 现有资源（UE Manny/Quinn 白模 + StarterContent 白盒场景），做动画重定向，统一风格。
> 用户已确认选角：战士=Vanguard、游荡者=Akai、牧师=Medea、守卫队长=Big Vegas、高台弩手=Ty；
> 范围=全量替换（含环境与材质）。

---

## 一、已完成

### 1. 技术验证结论（都是实测，别再踩）
| 能力 | 结论 |
|---|---|
| GLB 角色导入 | ✅ `AssetImportTask`（Interchange）可用，commandlet 模式即可 |
| **UB 退化根因（已解）** | DevAsset 的 Mixamo GLB 根 `Armature` 带 `scale=0.01`，Interchange 会把它逐级叠加到每根骨骼，导致骨骼缩放趋零、网格被压成几毫米。**必须先离线烘焙根缩放**，不能只改导入参数 |
| **GLB 预处理** | ✅ `Scripts/Assets/prepare_mixamo_glb.py`：烘焙 Armature 旋转/缩放（骨骼缩放全部归 1）、重算 IBM、蒙皮网格提到场景根、按目标身高归一化；输出 `Saved/MixamoFixed/*.glb` |
| IK Rig 自动建链 | ✅ `IKRigController.set_skeletal_mesh + apply_auto_generated_retarget_definition()`；Vanguard/Akai/Medea/Big Vegas/Ty 全过；**Ely 失败**（已弃用） |
| `IKRetargetBatchOperation.duplicate_and_retarget` | ✅ 支持 AnimSequence / BlendSpace / **AnimBlueprint**（连引用资产一起重定向）；❌ 不支持 SkeletalMesh |
| Mixamo FBX 原生动画导入 | ❌ 5.6 把 FBX 交给 Interchange：commandlet 下管线永不完成；编辑器模式弹模态框卡死。本机无 Blender。**原生 Mixamo 动画目前无法进库** |
| BlendSpace 重建采样 | ❌ Python 无 sample API → 步态只能走 ABP 整体重定向 |
| 批量重定向输出位置 | 只会落 `/Game` 根目录且同名自动去重 → `duplicate_asset + consolidate_assets` 搬到家目录，**随后删除根目录中间副本**（脚本已内置） |
| 运行方式铁律 | IK/重定向操作必须 **编辑器模式**（`-ExecutePythonScript`，不带 `-unattended`）；纯导入可走 commandlet（`-run=pythonscript -script=... -unattended`）；`-unattended` 下 `-ExecutePythonScript` 不执行；脚本收尾 `os._exit(0)`，**不要** `quit_editor()`；后台运行 + 轮询完成标记 + 结束后 `taskkill` |
| Build code 5 | 真实语法错误也会报 code 5；先在 `D:\UnrealEngine\UE_5.6\Engine\Source` 目录用 `cl.exe @<rsp>` 看真实诊断；清 `Intermediate/.../Development/TCInteraction` 后 `build.bat` 一次过 |

### 2. 已入库资产（2026-12-06 22:09 重导完成）
- 5 个角色：`/Game/Characters/Mixamo/<Key>/<Model>/SkeletalMeshes/...`
  - Fighter = Vanguard（高 182cm）
  - Rogue = **Akai_E_Espiritu**（180cm）
  - Cleric = Medea（170cm，源文件矮 10 倍已归一化）
  - GuardCaptain = Big_Vegas（195cm）
  - GuardCrossbow = Ty（190cm）
- 每角色 37 个重定向资产（ABP_Unarmed / ABP_Crouch + 攻击×4 / 受击×3 / 死亡 / 蹲伏过渡×2 及其引用）：
  `/Game/Characters/Mixamo/<Key>/Anims/<Key>_ABP_*`、`<Key>_MM_*`、`<Key>_MF_Unarmed_*`
- IK Rig 与 Retargeter：`/Game/Characters/Mixamo/_Rigs/IK_*`、`RTG_*`
- 流水线脚本（可重跑）：`Scripts/Assets/prepare_mixamo_glb.py` → `import_characters.py` → `retarget_anims.py`
- `/Game` 根目录的 215 个重定向中间副本已清理（`Content/*.uasset` 根目录为 0）

### 3. C++ 改造（已编译通过）
`Source/TCInteraction/Public/Private/TCCharacterBase.{h,cpp}`：
- 新增 `FTCVisualProfile`（Key/Mesh/ABP/蹲伏ABP/攻击×4/受击×3/死亡/蹲伏过渡×2），
  `ResolveVisualProfile(Key)` + `ResolveVisualKey()`；解析顺序：EntityId（守卫/牧师）→
  车卡职业卡 ClassId（Party_Investigator）→ 默认 Manny
- 攻击轮换/受击分级/死亡/蹲伏过渡全部改走档案；每个档案都有"资产缺失→回退默认 Manny"，
  无头回归永不因缺资产断链
- 材质染色（红/蓝/金）只对默认 Manny 生效；Mixamo 角色用自带贴图（阵营区分色丢失，见问题4）
- `FinalizeDeferredInitialization()` 补调 `ApplyCharacterVisuals()`（车卡换职业后换模型）
- 全部旧资产引用已收口到 TCCharacterBase（grep 确认无遗漏）

### 4. 验证状态（2026-12-06 22:24）
- 导入报告：`Saved/import_characters.txt`（身高/脚底高度正常，`foot_z≈0`）
- 重定向报告：`Saved/retarget_anims.txt`（5 角色各 produced 37 / moved 39 / ABP 校验通过）
- 无头回归 **11/11 PASS**（FailureCount=0）
- 视觉探针 **7/7 出图、亮度门禁全过**；人工审图：无粉色面片，角色比例/站姿/行走正常
- 旧导入警告（`Scale3D is (nearly) zero`、`skinned mesh is not root`）日志计数为 0

---

## 二、当前问题（按优先级）

### 问题1（P0）：✅ 已解决
- 根因：GLB 根 `Armature` 的 `scale=0.01`（cm→m）+ Interchange 逐骨叠加，骨骼缩放趋零。
- 修复：离线预处理（见上），重导 + 重定向 + 探针验证通过。
- 注意：以后换新角色/新动画，**必须先跑 `prepare_mixamo_glb.py`**，不要直接导入原始 DevAsset GLB。

### 问题2（P1）：原生 Mixamo 动画没有进来
- 现在跑的动画内容仍是 UE Manny 动画的重定向副本（骨架是 Mixamo 角色）。
- 若要真用 DevAsset 的 2317 条 Mixamo 动画：装 Blender（转换 FBX→GLB 或直接在 Blender 里重定向），
  或人工在编辑器里导入（非无头），之后逐角色 `duplicate_and_retarget`（链路已验证可行）。

### 问题3（已定）：游荡者模型 = Akai
- Ely 骨架自动建链失败，手工补链触发引擎断言崩溃；Akai（65 骨，与 Vanguard 同构）自动建链成功。
- C++、导入、重定向脚本均已统一到 Akai。

### 问题4（P2）：阵营区分色丢失
- Mixamo 角色不再叠 Paint Tint；玩家（蓝）与守卫（红）目前只靠模型区分。

### 问题5（P2）：车卡后换模未实机验证
- `FinalizeDeferredInitialization` 已补 `ApplyCharacterVisuals()`，但"车卡选游荡者 → 玩家模型
  变 Akai"这条链路没跑过实机。

### 问题6（P1）：提交状态
- ✅ 角色换装已提交：`a50f70c feat(art): 换装五名 Mixamo 角色并修复 GLB 导入退化`
  （`Content/Characters/Mixamo/`、`TCCharacterBase.{h,cpp}`、`Scripts/Assets/*`、README/docs）。
- ⏳ 环境替换未提交：`Content/Environment/CausalWorld/`、`Content/Maps/L_VS_DockyardGate.umap`、
  `Scripts/Assets/import_causalworld.py`、`Scripts/Levels/bake_vs_dockyard.py` + 文档。
- 注意 `.gitattributes` LFS（uasset 走 LFS）；`Intermediate/_TCI_broken_visual`、`_TCI_broken2`
  是清理残骸（gitignore 内，勿提交，可删）。
- `Scripts/Assets/probe_*.py` 是一次性探针脚本，可删可留（保留 `probe_bounds2.py` 有用）。

### 问题7（主体已完成，待风格微调）：环境全量替换（CausalWorld 包）
- ✅ **已导入 34 个精选 GLB/glTF**（`Scripts/Assets/import_causalworld.py`，commandlet）：
  - Architecture：`SM_Abbey_wall / wall_half / barrier / barrier_half / pillar / floor_tile_large /
    floor_tile_small_broken_A / floor_tile_small_weeds_A / floor_wood_large / floor_wood_large_dark /
    rubble_large`、`fence_gate`、`lantern_hanging`、`lantern_standing`
  - Props：`SM_Prop_box_large / box_small / box_stacked / crates_stacked / barrel_small / barrel_large /
    keg / torch_lit / candle_triple / bottle_A_labeled_brown|green / table_medium / chair / stool /
    shelf_small / banner_patternA_red|blue`
  - Nature：`tree_dead_medium`；Lighting：HDRI 已入库（未接 SkyLight）
  - 实际资产路径：`/Game/Environment/CausalWorld/<Category>/<Name>/<Name>/StaticMeshes/<Mesh>`
    （Interchange 会多套一层 `<Name>`，`bake_vs_dockyard.py` 的 `cw()` 已按此拼接）
- ✅ **关卡接入**（`bake_vs_dockyard.py`）：
  - 地面 4m 石板、北墙/东侧 4m 石墙、高台木栈道贴片、台阶/木桩材质、箱桶掩体、全掩体矮墙叠层、
    铁门/侧门视觉件、石柱、吊灯/落地灯、桌椅/酒瓶/蜡烛/书架、红蓝阵营旗帜、枯树、废墟礁石。
  - 碰撞策略：掩体保留原碰撞代理盒（`HiddenInGame`）决定掩体等级/占格，视觉网格 `NoCollision`；
    油桶/补给箱补 `simple box collision`；门扇 `NoCollision` + `CanEverAffectNavigation=False`
    （避免闭门状态把出口 NavMesh/网格烘死）。
  - 风格：PPV 去饱和 0.62 / ColorGain ≈0.72 / 对比 1.10 / WhiteTemp 5200K / 暗角 0.5；
    太阳 3.0 lux、天光 0.35、雾密度 0.014。
- ✅ **验证**（2026-12-06 23:0x）：`-TCVisualProbes` 7/7 PASS（均值 120~170）；
  无头回归 **11/11 PASS**（网格 200 格 / 困难 9 / 实体 9 / 出生点 4 / 探针 7 与换装前一致）。
- ⏳ 待微调：部分调色板木材偏浅粉（高台贴片与侧门）；HDRI 未接 SkyLight；Kenney FBX
  （Town_Fortifications / Town_Market_Buildings）因 UE 5.6 Interchange FBX commandlet 卡死未导入。
- **用户约束（2026-12-06 晚）**：用户前台在打游戏，**禁止前台拉起编辑器/游戏窗口**。
  - ✅ 已提供 `Scripts/tools/run_hidden.py`：CreateDesktop + `STARTUPINFO.lpDesktop` 把 UE 进程放到隐藏桌面；
    实测 `-ExecutePythonScript` 重烘、`-game` 探针截图、`-TCHudShot` 均可后台运行且不抢前台焦点。
  - 视觉探针（`-game -windowed`）与需要 RHI 的编辑器脚本仍尽量合并成一次后台任务；
  - 无头回归 `-game -nullrhi -unattended` 无窗口，可直接后台跑。

### 问题8（已修）：环境换装后的落地 / 战斗网格 / 战斗移动动画
- **人物悬空 + 网格不可见**：地板/栈道贴片 `bottom_z` 误把 cm 当 m（-0.14 / 199.86），
  贴片整体抬高 15cm；人物站在碰撞面（Z=0）而可见地面在 15cm，战斗网格画在 Z=1.5~4.5cm 被埋。
  修正为地板 `-14.9`、栈道 `185.1`，贴片顶面与碰撞面齐平。
- **战斗移动无动画**：`UTCCombatMovementComponent` 用 `SetActorLocation` 驱动并 `DisableMovement()`，
  ABP 的 Walking locomotion 不播（角色滑步）。新增 `OnMoveAnimStateChanged` 动态委托，
  `ATCCharacterBase` 收到后循环播放 `<Key>_MF_Unarmed_Walk_Fwd` 动态蒙太奇，停走/借机挂起时停止。
- **验证**：隐藏桌面重烘 + 探针 7/7 PASS；`-TCHudShot -TCDemoCombat` 截图确认绿色可达格 /
  蓝色当前格 / 红色威胁格全部可见；无头回归 11/11 PASS。提交 `04b1601`。

---

## 三、建议的续做顺序
1. ✅ 环境替换已提交（`7c881c0` 接入 + `04b1601` 落地/网格/动画修复）
2. 风格微调（可选）：木材调色板压暗/去粉、HDRI 接 SkyLight、远处海面/天空压暗
3. 实机车卡换模 + 潜行 + 战斗动画走查（M2 检查单 `docs/M2_手玩检查单.md` 顺带过一遍）
4. （可选）Blender 引入原生 Mixamo 动画
5. （可选）阵营区分色方案（材质实例参数/描边/肩甲挂件）

---

## 四、2026-12-07 上午：风格微调落地（已烘焙 + 已验证）

> 目标从"继续调画面"切成"保证能跑、编辑器能开"，风格只做了低风险的一轮，细节留给人工在编辑器里收。

### 4.1 做了什么

| 项 | 做法 | 落点 |
|---|---|---|
| 木材"浅粉" | 给每个 CW 网格材质挂**分级子实例**（`BaseColorFactor` 乘色 + 可选粗糙度），不碰共享母材质与贴图 | `/Game/Environment/CausalWorld/_Graded/MI_*_Graded`（20 个） |
| 高台踏面 | `floor_wood`（石板色相）→ `floor_wood_dark`（深木板） | `bake_vs_dockyard.py` |
| HDRI 接天光 | Interchange 已把 1k 黄昏 HDRI 导成 **TextureCube**，直接塞 SkyLight cubemap + 关实时捕获，强度 0.62 | 同上 |
| 天空黄昏化 | SkyAtmosphere `rayleigh=0.28 / mie=0.85`，直射光调暖 (1.0,0.86,0.68) | 同上 |
| 远景压暗 | 雾密度 0.014→0.022、散射色压到 (0.115,0.145,0.215)；海面/泥水各建分级实例压暗 | 同上 |
| 曝光 | PPV `auto_exposure_bias` -2.0→-1.65，ColorGain 微暖 | 同上 |

### 4.2 两个坑（都写进脚本注释了，别再踩）

1. **白盒 Cube 不能套 CausalWorld 材质**：CW 贴图是整张调色板图集，Cube 的 UV 是 0..1 全覆盖，台阶/底板会直接变"彩虹条纹"。白盒件继续用 StarterContent。
2. **不要抬 RoughnessFactor 去"去粉"**：粗糙度 0.45→0.94 会抹掉高光 sheen，暴露出调色板本身的彩色色带，画面更乱。只压 BaseColorFactor。

顺手修的真 bug：`mesh_material()` 原来读 `get_editor_property("materials")`（那是 SkeletalMesh 的属性），StaticMesh 上永远抛异常→静默返回 None，导致分级材质一个都没生成、地面底板退回 StarterContent。改成读 `static_materials` 后生效（烘焙日志有 `[Grade] 分级材质：69 个 Actor 已套用` 可核）。

### 4.3 验证（2026-12-07 10:33~10:51）

- 视觉探针 **7/7 PASS**，均值 98~123（比换装前 120~190 暗一档，符合黄昏设定，仍远高于 12 的暗场门禁）
- 无头回归 **11/11 PASS**，`FailureCount=0`；网格 200 格 / 困难 9 / 实体 9 / 出生点 4 / 探针 7 与换装前一致
- SUDS Lint 0 错误 0 警告
- 新增 `Scripts/tools/verify_editor_boot.py`：编辑器开机自检（资产 7 项 + 关卡可打开 + Actor 数），结果 `Saved/verify_editor_boot.txt` = **PASS**，日志无 out-of-date / 模块加载失败

### 4.4 环境问题（P1，交人工处理）：命令行增量编译现在会失败

- 现象：`build.bat` 所有编译动作 0.2s 内 `Exited with error code 5`、**cl 无任何输出**；同一份 `.rsp` 手动 `cl.exe @rsp` 却能编过（exit 0、生成 obj）。
- 已排除：代码语法（手动编译通过）、沙箱开关、单线程（`-MaxParallelActions=1` 同样失败）、Defender 实时防护（本机已关）。
- 判断：是"从 Agent 进程树里拉起 cl"这一层的环境问题，不是工程问题。
- 处理建议：**在你自己的资源管理器 / VS / 终端里双击 `Scripts\build.bat`** 编一次即可；工程侧无需改动。
- 当前二进制与源码一致：`TCGameMode.cpp` 今天临时加的演示延迟参数已回退，未留下需要重编的改动。

### 4.5 剩余可调（留给人工）

- 木材色带：CausalWorld 的贴图是调色板图集，`floor_wood` 的踏面偏"砖红"，可在编辑器里直接改 `_Graded` 实例的 BaseColorFactor，或换网格。
- 海面亮度主要来自天光反射，改 base color 影响有限；要更暗就压 SkyLight 或换材质。
- 阵营区分色（问题 4）仍未做；建议做法：Mixamo 材质同为 Interchange MIC，可挂"描边/脚踏色环"而不是染全身。
