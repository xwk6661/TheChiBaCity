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

### 问题6（P1）：**全部改动未提交**
- 工作区：`Content/Characters/Mixamo/`（网格/材质/贴图/动画/IK Rig）+ `TCCharacterBase.{h,cpp}` +
  `Scripts/Assets/{prepare_mixamo_glb,import_characters,retarget_anims}.py` + 本文档。
- 注意 `.gitattributes` LFS（uasset 走 LFS）；`Intermediate/_TCI_broken_visual`、`_TCI_broken2`
  是清理残骸（gitignore 内，勿提交，可删）。
- `Scripts/Assets/probe_*.py` 是一次性探针脚本，可删可留（保留 `probe_bounds2.py` 有用）。

### 问题7（未开始）：环境全量替换（CausalWorld 包）
- `E:\llmUsage\DevAsset\Model\CausalWorld_AssetLibrary`（985 项 CC0，中世纪低模），
  导入指南在其 `Docs/UE5_IMPORT_AND_STYLE_GUIDE.md`（含 Kenney FBX 需 scale 2.0~2.5、
  主材质去饱和 0.25~0.35 等风格统一配方）。
- 接入点：`Scripts/Levels/bake_vs_dockyard.py` 替换白盒方块（木箱/木桶/门/栈道/灯），
  重烘后必须重过 docs/04 §3.3 五条网格契约与 `-TCGridAudit`。
- 风格统一：后期体去饱和/冷色/微雾暗角（任务5），SkyLight 可换库里 HDRI。

---

## 三、建议的续做顺序
1. 提交：资产 + C++ + 脚本一个 feat 提交，文档同步（README §5.5/§6、docs/05 Gate2）
2. 实机车卡换模 + 潜行 + 战斗动画走查（M2 检查单 `docs/M2_手玩检查单.md` 顺带过一遍）
3. 环境替换（CausalWorld）→ 重烘 → 四道验收门禁
4. （可选）Blender 引入原生 Mixamo 动画
5. （可选）阵营区分色方案（材质实例参数/描边/肩甲挂件）
