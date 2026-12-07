# -*- coding: utf-8 -*-
# ============================================================================
# TheChiBaCity - L_VS_DockyardGate 白盒关卡烘焙脚本（M2 垂直切片）
#
# 铁律（docs/04 §3.2）：
#   1. 严禁 -nullrhi 运行本脚本（材质/灯光/StaticMesh 初始化会失败）
#   2. 幂等：先删旧关卡资产再重建，连跑 10 次结果一致
#   3. 所有落地物件走 UTCTerrainLibrary 的 Z 贴合，禁止手填估算 Z
#   4. EntityId 由稳定字符串确定性推导 Guid，重跑不破坏存档兼容
#
# 运行：
#   Scripts\bake_level.bat bake_vs_dockyard.py
# 或：
#   UnrealEditor-Cmd.exe <Project>.uproject -ExecutePythonScript="...\bake_vs_dockyard.py" -unattended -nosplash
# ============================================================================

import math
import os
import time

import unreal

LEVEL_PATH = "/Game/Maps/L_VS_DockyardGate"
MAP_CODE = "VS"

MESH_CUBE = "/Engine/BasicShapes/Cube.Cube"
MESH_CYLINDER = "/Engine/BasicShapes/Cylinder.Cylinder"
MESH_CONE = "/Engine/BasicShapes/Cone.Cone"
MESH_PLANE = "/Engine/BasicShapes/Plane.Plane"
MAT_BASIC = "/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"
MAT_GRID = "/Engine/EngineMaterials/WorldGridMaterial.WorldGridMaterial"

# StarterContent 资源（优先真实码头质感，缺失时回退白盒）
MAT_COBBLE = "/Game/StarterContent/Materials/M_CobbleStone_Rough.M_CobbleStone_Rough"
MAT_WOOD_DECK = "/Game/StarterContent/Materials/M_Wood_Floor_Walnut_Worn.M_Wood_Floor_Walnut_Worn"
MAT_WOOD_OAK = "/Game/StarterContent/Materials/M_Wood_Oak.M_Wood_Oak"
MAT_WOOD_PINE = "/Game/StarterContent/Materials/M_Wood_Pine.M_Wood_Pine"
MAT_WOOD_WALNUT = "/Game/StarterContent/Materials/M_Wood_Walnut.M_Wood_Walnut"
MAT_BRICK_STONE = "/Game/StarterContent/Materials/M_Brick_Hewn_Stone.M_Brick_Hewn_Stone"
MAT_METAL_RUST = "/Game/StarterContent/Materials/M_Metal_Rust.M_Metal_Rust"
MAT_METAL_STEEL = "/Game/StarterContent/Materials/M_Metal_Steel.M_Metal_Steel"
MAT_WATER_OCEAN = "/Game/StarterContent/Materials/M_Water_Ocean.M_Water_Ocean"
MESH_DOOR_FRAME = "/Game/StarterContent/Props/SM_DoorFrame.SM_DoorFrame"
MESH_LAMP_WALL = "/Game/StarterContent/Props/SM_Lamp_Wall.SM_Lamp_Wall"
MESH_ROCK = "/Game/StarterContent/Props/SM_Rock.SM_Rock"
MESH_BUSH = "/Game/StarterContent/Props/SM_Bush.SM_Bush"
MESH_TABLE = "/Game/StarterContent/Props/SM_TableRound.SM_TableRound"
MESH_CHAIR = "/Game/StarterContent/Props/SM_Chair.SM_Chair"
MESH_PILLAR = "/Game/StarterContent/Architecture/Pillar_50x500.Pillar_50x500"
MESH_FLOOR_400 = "/Game/StarterContent/Architecture/Floor_400x400.Floor_400x400"
MESH_WALL_400 = "/Game/StarterContent/Architecture/Wall_400x300.Wall_400x300"

# ---------------------------------------------------------------------------
# CausalWorld 中世纪环境资产（2026-12-06 全量换装）
# 导入脚本：Scripts/Assets/import_causalworld.py（GLB 米制，Uniform Scale=1）
# 资产路径固定为 /Game/Environment/CausalWorld/<Category>/<Name>/StaticMeshes/<Mesh>
# ---------------------------------------------------------------------------
CW_ROOT = "/Game/Environment/CausalWorld"
# CausalWorld 的 1k 黄昏 HDRI（Interchange 已导入为 TextureCube，可直接做 SkyLight cubemap）
HDRI_CUBEMAP = (CW_ROOT + "/Lighting/HDRI_Abbey_Dusk_Kloppenheim02_1k/"
                "HDRI_Abbey_Dusk_Kloppenheim02_1k.HDRI_Abbey_Dusk_Kloppenheim02_1k")


def cw(category, name, mesh=None):
    # Interchange 会在 destination_path/<Name>/ 下再建一层 <Name>/StaticMeshes，
    # 实际路径为 .../<Category>/<Name>/<Name>/StaticMeshes/<Mesh>（导入报告已核实）。
    mesh_name = mesh if mesh else name
    return "%s/%s/%s/%s/StaticMeshes/%s.%s" % (CW_ROOT, category, name, name, mesh_name, mesh_name)


CW = {
    # 建筑
    "wall":           cw("Architecture", "SM_Abbey_wall"),
    "wall_half":      cw("Architecture", "SM_Abbey_wall_half"),
    "barrier":        cw("Architecture", "SM_Abbey_barrier"),
    "barrier_half":   cw("Architecture", "SM_Abbey_barrier_half"),
    "pillar":         cw("Architecture", "SM_Abbey_pillar"),
    "floor_tile":     cw("Architecture", "SM_Abbey_floor_tile_large"),
    "floor_broken":   cw("Architecture", "SM_Abbey_floor_tile_small_broken_A"),
    "floor_weeds":    cw("Architecture", "SM_Abbey_floor_tile_small_weeds_A"),
    "floor_wood":     cw("Architecture", "SM_Abbey_floor_wood_large"),
    "floor_wood_dark": cw("Architecture", "SM_Abbey_floor_wood_large_dark"),
    "rubble":         cw("Architecture", "SM_Abbey_rubble_large"),
    "gate":           cw("Architecture", "fence_gate"),
    "lantern_hang":   cw("Architecture", "lantern_hanging"),
    "lantern_stand":  cw("Architecture", "lantern_standing"),
    # 道具（chest 在源 GLB 里拆成 body+lid 两个 StaticMesh，这里用单网格的箱桶）
    "box_large":      cw("Props", "SM_Prop_box_large"),
    "box_small":      cw("Props", "SM_Prop_box_small"),
    "box_stacked":    cw("Props", "SM_Prop_box_stacked"),
    "crates":         cw("Props", "SM_Prop_crates_stacked"),
    "barrel":         cw("Props", "SM_Prop_barrel_small"),
    "barrel_large":   cw("Props", "SM_Prop_barrel_large"),
    "keg":            cw("Props", "SM_Prop_keg"),
    "torch":          cw("Props", "SM_Prop_torch_lit"),
    "candle":         cw("Props", "SM_Prop_candle_triple"),
    "bottle_brown":   cw("Props", "SM_Prop_bottle_A_labeled_brown"),
    "bottle_green":   cw("Props", "SM_Prop_bottle_A_labeled_green"),
    "table":          cw("Props", "SM_Prop_table_medium"),
    "chair":          cw("Props", "SM_Prop_chair"),
    "stool":          cw("Props", "SM_Prop_stool"),
    "shelf":          cw("Props", "SM_Prop_shelf_small"),
    "banner_red":     cw("Props", "SM_Prop_banner_patternA_red"),
    "banner_blue":    cw("Props", "SM_Prop_banner_patternA_blue"),
    # 自然
    "tree":           cw("Nature", "tree_dead_medium"),
}

actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)


def load_opt(path, fallback=None):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        asset = unreal.EditorAssetLibrary.load_asset(path)
        if asset:
            return asset
    return fallback


_cube = unreal.EditorAssetLibrary.load_asset(MESH_CUBE)
_cylinder = unreal.EditorAssetLibrary.load_asset(MESH_CYLINDER)
_cone = unreal.EditorAssetLibrary.load_asset(MESH_CONE)
_plane = unreal.EditorAssetLibrary.load_asset(MESH_PLANE)
_mat = unreal.EditorAssetLibrary.load_asset(MAT_BASIC)
_grid_mat = unreal.EditorAssetLibrary.load_asset(MAT_GRID)

_mat_cobble = load_opt(MAT_COBBLE, _grid_mat)
_mat_wood_deck = load_opt(MAT_WOOD_DECK, _grid_mat)
_mat_wood_oak = load_opt(MAT_WOOD_OAK, _grid_mat)
_mat_wood_pine = load_opt(MAT_WOOD_PINE, _grid_mat)
_mat_wood_walnut = load_opt(MAT_WOOD_WALNUT, _grid_mat)
_mat_brick = load_opt(MAT_BRICK_STONE, _grid_mat)
_mat_rust = load_opt(MAT_METAL_RUST, _grid_mat)
_mat_steel = load_opt(MAT_METAL_STEEL, _grid_mat)
_mat_water = load_opt(MAT_WATER_OCEAN, _grid_mat)

_mesh_door_frame = load_opt(MESH_DOOR_FRAME)
_mesh_lamp = load_opt(MESH_LAMP_WALL)
_mesh_rock = load_opt(MESH_ROCK)
_mesh_bush = load_opt(MESH_BUSH)
_mesh_table = load_opt(MESH_TABLE)
_mesh_chair = load_opt(MESH_CHAIR)
_mesh_pillar = load_opt(MESH_PILLAR)
_mesh_floor_400 = load_opt(MESH_FLOOR_400)
_mesh_wall_400 = load_opt(MESH_WALL_400)

_cw_mesh = {}
_CW_MISSING = []
for _key, _path in CW.items():
    _cw_mesh[_key] = load_opt(_path)
    if _cw_mesh[_key] is None:
        _CW_MISSING.append(_key)


def mesh_material(mesh_path):
    """取静态网格第 0 槽材质，用于给白盒碰撞体套用 CausalWorld 材质 / 做分级子实例。

    注意：UStaticMesh 的槽位属性叫 `static_materials`（FStaticMaterial）；`materials` 是
    USkeletalMesh 的。2026-12-07 踩坑：这里只写了 `materials`，一直静默返回 None，
    于是 (a) 地面底板/木桩退回 StarterContent 材质，(b) 全部 CW 装饰件的分级材质都没生成，
    木材"浅粉"看起来像没改过——排查时先怀疑这条。
    """
    mesh = load_opt(mesh_path)
    if not mesh:
        return None
    for prop in ("static_materials", "materials"):
        try:
            mats = mesh.get_editor_property(prop)
        except Exception:
            continue
        if not mats:
            continue
        for mat in mats:
            try:
                mi = mat.get_editor_property("material_interface")
            except Exception:
                mi = None
            if mi:
                return mi
    return None


_mat_cw_stone = mesh_material(CW["floor_tile"]) or _mat_cobble
_mat_cw_wood = mesh_material(CW["floor_wood_dark"]) or _mat_wood_deck

# ---------------------------------------------------------------------------
# 调色板分级（2026-12-07 风格微调）
#
# Interchange 导入的 GLB 材质全部派生自 /InterchangeAssets/gltf/MaterialInstances/MI_Default_Opaque，
# 每个网格自带的 MIC 都继承 BaseColorFactor / RoughnessFactor —— 所以可以给每个网格材质挂一个
# "分级子实例"，只改系数、不碰共享母材质与贴图（可逆、可重跑、不动导入产物）。
#
# 为什么要分级：16-bit 调色板本身偏亮，木材在 PPV 去饱和后呈"浅粉"（高台木栈道、侧门木板最明显）。
# 做法是按材质族乘一个偏暖的压暗系数并抬高粗糙度（高光收敛后粉感消失）。
# 光源件（灯笼/火把/蜡烛）与阵营旗（红/蓝编码）禁改，否则会破坏发光与队伍识别。
# ---------------------------------------------------------------------------
GRADED_DIR = "/Game/Environment/CausalWorld/_Graded"

# 只压 BaseColorFactor，不动 RoughnessFactor。
# 2026-12-07 实测：把粗糙度从 0.45 抬到 0.94 会把表面高光sheen 抹掉，暴露出 16-bit 调色板
# 贴图本身的"彩虹色带"（同材质的相邻砖块取自色板的不同色阶），画面反而更乱。
# 结论：原材质的"浅粉"有一半来自强高光反射（黄昏天光 + 低粗糙度），所以压色 + 降天光即可，
# 粗糙度保持导入值。
GRADE_WOOD = dict(base=(0.55, 0.45, 0.37, 1.0), roughness=0.85)
GRADE_STONE = dict(base=(0.72, 0.70, 0.66, 1.0))

GRADE_FAMILY = {}
for _key in ("wall", "wall_half", "barrier", "barrier_half", "pillar",
             "floor_tile", "floor_broken", "floor_weeds", "rubble"):
    GRADE_FAMILY[_key] = "Stone"
for _key in ("floor_wood", "floor_wood_dark", "gate", "box_large", "box_small",
             "box_stacked", "crates", "barrel", "barrel_large", "keg",
             "table", "chair", "stool", "shelf", "tree"):
    GRADE_FAMILY[_key] = "Wood"

# 发光件与阵营编码件不参与分级
SKIP_GRADE = {"banner_red", "banner_blue", "torch", "candle", "lantern_hang", "lantern_stand"}

_graded_cache = {}


def ensure_mic(asset_name, parent, vec_params=None, scalar_params=None):
    """幂等地建/更新一个材质实例（父材质变了就重挂父，参数每次覆盖写）。"""
    if parent is None:
        return None
    path = GRADED_DIR + "/" + asset_name
    mic = None
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mic = unreal.EditorAssetLibrary.load_asset(path)
    if mic is None:
        try:
            factory = unreal.MaterialInstanceConstantFactoryNew()
            mic = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
                asset_name, GRADED_DIR, unreal.MaterialInstanceConstant, factory)
        except Exception as exc:  # noqa: BLE001
            log("[Grade] 创建材质实例失败 %s：%r" % (asset_name, exc))
            return parent
    if mic is None:
        return parent
    try:
        if mic.get_editor_property("parent") != parent:
            unreal.MaterialEditingLibrary.set_material_instance_parent(mic, parent)
        # 清掉上一轮遗留的覆盖参数（例如早期版本设过 RoughnessFactor）：
        # 否则"只压基色"的新配方会把旧粗糙度覆盖带着跑，画面无法复现。
        try:
            unreal.MaterialEditingLibrary.clear_all_material_instance_parameters(mic)
        except Exception:
            pass
        for pname, value in (vec_params or {}).items():
            unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mic, pname, value)
        for pname, value in (scalar_params or {}).items():
            unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mic, pname, value)
        unreal.MaterialEditingLibrary.update_material_instance(mic)
        unreal.EditorAssetLibrary.save_loaded_asset(mic)
        return mic
    except Exception as exc:  # noqa: BLE001
        log("[Grade] 材质实例参数写入失败 %s：%r" % (asset_name, exc))
        return parent


def deco_material(mesh_key):
    """取该装饰件的分级材质（无配方/无基材时返回 None，即用网格自带材质）。"""
    if mesh_key in SKIP_GRADE:
        return None
    family = GRADE_FAMILY.get(mesh_key)
    if family is None:
        return None
    mesh_path = CW.get(mesh_key)
    if not mesh_path:
        return None
    cached = _graded_cache.get(mesh_path)
    if cached is not None:
        return cached
    base = mesh_material(mesh_path)
    if base is None:
        return None
    recipe = GRADE_WOOD if family == "Wood" else GRADE_STONE
    mesh_name = mesh_path.split("/")[-1].split(".")[0]
    scalar = {}
    if recipe.get("roughness") is not None:
        scalar["RoughnessFactor"] = recipe["roughness"]
    mic = ensure_mic("MI_%s_%s_Graded" % (mesh_name, family), base,
                     vec_params={"BaseColorFactor": unreal.LinearColor(*recipe["base"])},
                     scalar_params=scalar)
    _graded_cache[mesh_path] = mic
    return mic


def environment_mic(asset_name, parent, vec_params=None):
    """环境专用材质实例（海水/泥水），同一套 ensure_mic。"""
    return ensure_mic(asset_name, parent, vec_params=vec_params)


# create_asset 不会自动建目录，先确保分级材质目录存在（幂等）
try:
    unreal.EditorAssetLibrary.make_directory(GRADED_DIR)
except Exception:
    pass


# 白盒（Engine Cube）不能套 CausalWorld 的调色板材质：这些贴图是"一整张图集"，
# Cube 的 UV 是 0..1 全覆盖，会把整张色板（赤橙黄绿青蓝紫）铺在台阶/底板上——实测直接变彩虹台阶。
# 因此白盒件仍用 StarterContent 的平面木纹/石纹（可正常平铺），CW 材质只给 CW 自己的网格用。
_mat_cw_stone = _mat_cobble
_mat_cw_wood = _mat_wood_deck

# 远处海面在黄昏里必须是压暗的暗青，不能用 StarterContent 那套明亮"度假海"；
# 泥泞洼地同理，换成偏浊的土褐，避免和真正的深水抢读。
_mat_ocean_dusk = environment_mic("MI_Env_Ocean_Dusk", _mat_water, vec_params={
    "Water Base Color": unreal.LinearColor(0.028, 0.042, 0.062, 1.0),
    "Wave Crest Color": unreal.LinearColor(0.080, 0.105, 0.135, 1.0),
})
_mat_mud_puddle = environment_mic("MI_Env_MudPuddle", _mat_water, vec_params={
    "Water Base Color": unreal.LinearColor(0.055, 0.048, 0.030, 1.0),
    "Wave Crest Color": unreal.LinearColor(0.075, 0.068, 0.046, 1.0),
})




def ensure_box_collision(mesh_path):
    """给交互/门用的 CausalWorld 网格补一个 simple box collision（幂等）。"""
    mesh = load_opt(mesh_path)
    if not mesh:
        return False
    try:
        sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        if sub is None:
            log("[CW] StaticMeshEditorSubsystem 不可用，跳过碰撞：%s" % mesh_path)
            return False
        if sub.get_simple_collision_count(mesh) > 0:
            return True
        shape = None
        for enum_name in ("ScriptCollisionShapeType", "ScriptingCollisionShapeType"):
            enum_cls = getattr(unreal, enum_name, None)
            if enum_cls is not None and hasattr(enum_cls, "BOX"):
                shape = enum_cls.BOX
                break
        if shape is None:
            log("[CW] 找不到 BOX 碰撞枚举：%s" % mesh_path)
            return False
        sub.add_simple_collisions(mesh, shape)
        unreal.EditorAssetLibrary.save_loaded_asset(mesh)
        log("[CW] 已生成 simple box collision：%s" % mesh_path)
        return True
    except Exception as exc:  # noqa: BLE001
        log("[CW] 碰撞生成失败 %s：%r" % (mesh_path, exc))
        return False


def load_class(path):
    """按 /Script/Module.Class 取类，避免依赖 unreal 模块属性名（引擎/插件类名不稳定）"""
    cls = unreal.load_class(None, path)
    if cls is None:
        raise RuntimeError("找不到类：" + path)
    return cls


CLS_GRID_VOLUME = load_class("/Script/TCGrid.TCGridVolume")
CLS_DIFFICULT_ZONE = load_class("/Script/TCGrid.TCDifficultTerrainZone")
CLS_INTERACTABLE = load_class("/Script/TCInteraction.TCInteractableActor")
CLS_DOOR = load_class("/Script/TCInteraction.TCDoorActor")
CLS_EXIT_ZONE = load_class("/Script/TCInteraction.TCExitZone")
CLS_PARTY = load_class("/Script/TCInteraction.TCPartyCharacter")
CLS_NPC = load_class("/Script/TCInteraction.TCNPCCharacter")


def log(msg):
    unreal.log("[BakeDockyard] " + msg)


def ensure_level():
    """幂等：已存在则载入并清空 Actor（禁止删除资产——资产可能正是当前打开的地图，
    删除会触发 LevelInstanceSubsystem::OnAssetsPreDelete 崩溃）"""
    if unreal.EditorAssetLibrary.does_asset_exist(LEVEL_PATH):
        level_subsystem.load_level(LEVEL_PATH)
        removed = 0
        for actor in actor_subsystem.get_all_level_actors():
            try:
                actor_subsystem.destroy_actor(actor)
                removed += 1
            except Exception:
                pass
        log("已载入并清空旧关卡，移除 %d 个 Actor" % removed)
        return

    if not level_subsystem.new_level(LEVEL_PATH):
        raise RuntimeError("创建关卡失败：" + LEVEL_PATH)
    log("已创建空关卡 " + LEVEL_PATH)


def spawn_box(name, location, size_cm, folder, mesh=None, material=None, collision="BlockAll", affect_nav=True):
    """axis-aligned box：size_cm = (X,Y,Z) 实际尺寸，pivot 在中心"""
    actor = actor_subsystem.spawn_actor_from_class(unreal.StaticMeshActor, location, unreal.Rotator(0, 0, 0))
    actor.set_actor_label(name)
    actor.set_folder_path(folder)
    comp = actor.static_mesh_component
    comp.set_static_mesh(mesh if mesh else _cube)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    comp.set_collision_profile_name(collision)
    try:
        comp.set_editor_property("can_ever_affect_navigation", affect_nav)
    except Exception:
        pass
    if material:
        comp.set_material(0, material)
    actor.set_actor_scale3d(unreal.Vector(size_cm[0] / 100.0, size_cm[1] / 100.0, size_cm[2] / 100.0))
    return actor


def spawn_prop(name, mesh, location, rotation, scale, folder, collision="BlockAll", material=None, affect_nav=False):
    if not mesh:
        return None
    actor = actor_subsystem.spawn_actor_from_class(unreal.StaticMeshActor, location, rotation)
    actor.set_actor_label(name)
    actor.set_folder_path(folder)
    comp = actor.static_mesh_component
    comp.set_static_mesh(mesh)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    comp.set_collision_profile_name(collision)
    try:
        comp.set_editor_property("can_ever_affect_navigation", affect_nav)
    except Exception:
        pass
    if material:
        comp.set_material(0, material)
    actor.set_actor_scale3d(scale)
    return actor


def spawn_deco(name, mesh_key, location, yaw=0.0, target_size=None, target_height=None,
               bottom_z=None, folder="00_Terrain_And_Floors", material=None):
    """放置 CausalWorld 装饰网格：无碰撞、不影响导航，按目标尺寸/高度缩放，底面贴到 bottom_z。

    CausalWorld 的 GLB 枢轴在底部中心；用 target_size（cm）或 target_height（cm）统一收口，
    避免不同套件源尺寸差异（例如 bottle 源高 88cm，桌上只需要 30cm）。
    """
    mesh = _cw_mesh.get(mesh_key)
    if not mesh:
        return None
    b = mesh.get_bounds()
    ext = b.box_extent
    size = unreal.Vector(max(ext.x * 2.0, 0.01), max(ext.y * 2.0, 0.01), max(ext.z * 2.0, 0.01))
    scale = unreal.Vector(1.0, 1.0, 1.0)
    if target_size:
        scale.x = target_size[0] / size.x
        scale.y = target_size[1] / size.y
        scale.z = target_size[2] / size.z
    elif target_height:
        k = target_height / size.z
        scale = unreal.Vector(k, k, k)
    bottom_offset = (b.origin.z - ext.z) * scale.z
    base_z = bottom_z if bottom_z is not None else location.z
    if material is None:
        material = deco_material(mesh_key)
    return spawn_prop(name, mesh, unreal.Vector(location.x, location.y, base_z - bottom_offset),
                      make_rot(yaw=yaw), scale, folder, collision="NoCollision",
                      material=material, affect_nav=False)


def hide_in_game(actor):
    """碰撞代理：关卡里保留碰撞/烘焙语义，游戏中隐藏（视觉由 CausalWorld 装饰网格承担）。"""
    if actor:
        actor.set_actor_hidden_in_game(True)
    return actor


def mark_no_walk_surface(actor, label=""):
    """给道具打 `TCNoWalkSurface`：它的顶面不得被烘焙成战斗格（只有地形/建筑面才算地板）。

    不这么做的话，一个对齐到格心的 120cm 掩体会在 100cm 高度给自己造一格"可站立的箱顶"，
    角色能爬到箱子上甚至墙头上——实测会多出 100/155/240cm 的孤立高格。
    """
    if not actor:
        return
    actor.set_editor_property("tags", [unreal.Name("TCNoWalkSurface")])


def spawn_entity(actor_class, entity_id, location, folder, label=None):
    actor = actor_subsystem.spawn_actor_from_class(actor_class, location, unreal.Rotator(0, 0, 0))
    actor.set_actor_label(label if label else entity_id)
    actor.set_folder_path(folder)
    actor.set_entity_id_from_string(entity_id)
    return actor


CELL_SIZE_CM = 150.0


def snap_cell_center(value):
    """把世界坐标吸附到最近的格心：格心 = (n + 0.5) * 150。

    为什么必须吸附：网格烘焙用「格心 ±60cm」探测盒判可走。120cm 的箱子若正好压在格线上，
    离四个格心都只有 75cm，探测盒会同时盖到 2×2 个格心 —— 一个箱子把 4 格烘成不可走，
    这就是「箱子附近一大片空白」的根因。占格物中心必须落在格心，尺寸 ≤ 一格。
    """
    index = round(value / CELL_SIZE_CM - 0.5)
    return (index + 0.5) * CELL_SIZE_CM


def make_rot(pitch=0.0, yaw=0.0, roll=0.0):
    r = unreal.Rotator()
    r.pitch = pitch
    r.yaw = yaw
    r.roll = roll
    return r


def look_at(from_loc, to_loc):
    """由机位与目标点计算朝向，避免手填 Rotator 导致对着空处"""
    dx = to_loc.x - from_loc.x
    dy = to_loc.y - from_loc.y
    dz = to_loc.z - from_loc.z
    yaw = math.degrees(math.atan2(dy, dx))
    pitch = math.degrees(math.atan2(dz, math.sqrt(dx * dx + dy * dy)))

    # 注意：Python 里 unreal.Rotator(a,b,c) 的位置参数顺序不可靠，逐字段赋值最稳
    rotator = unreal.Rotator()
    rotator.pitch = pitch
    rotator.yaw = yaw
    rotator.roll = 0.0
    return rotator


def ground(location, half_height=0.0):
    """统一 Z 贴合：基底 / 角色"""
    if half_height > 0.0:
        return unreal.TCTerrainLibrary.snap_character_to_ground(None, location, half_height)
    return unreal.TCTerrainLibrary.snap_base_to_ground(None, location)


def build_terrain():
    # 主地面 24m x 18m 碰撞基底 + 4m 中世纪石板铺砖（CausalWorld，无碰撞装饰）
    spawn_box("Floor_Main", unreal.Vector(0, 0, -50), (2400, 1800, 100), "00_Terrain_And_Floors", material=_mat_cw_stone)
    if _cw_mesh.get("floor_tile"):
        for ix, fx in enumerate([-1200, -800, -400, 0, 400, 800]):
            for iy, (fy, sy) in enumerate([(-900, 1.0), (-500, 1.0), (-100, 1.0), (300, 1.0), (700, 0.5)]):
                spawn_deco("Env_CobbleTile_%d_%d" % (ix, iy), "floor_tile", unreal.Vector(fx, fy, 0),
                           target_size=(400.0, 400.0 * sy, 15.0), bottom_z=-14.9,
                           folder="00_Terrain_And_Floors")
        # 破损/杂草砖点缀（叠在石板之上 0.1cm，避免 z-fighting）
        for idx, (bx, by, byaw) in enumerate([(-1000, 500, 12.0), (300, -700, 63.0), (700, 200, -25.0)]):
            spawn_deco("Env_BrokenTile_%02d" % idx, "floor_broken", unreal.Vector(bx, by, 0),
                       yaw=byaw, target_size=(200.0, 200.0, 15.0), bottom_z=-14.8,
                       folder="00_Terrain_And_Floors")
    elif _mesh_floor_400:
        for ix, fx in enumerate([-1200, -800, -400, 0, 400, 800]):
            for iy, (fy, sy) in enumerate([(-900, 1.0), (-500, 1.0), (-100, 1.0), (300, 1.0), (700, 0.5)]):
                spawn_prop("Env_CobbleTile_%d_%d" % (ix, iy), _mesh_floor_400, unreal.Vector(fx, fy, 0.4),
                           unreal.Rotator(0, 0, 0), unreal.Vector(1.0, sy, 1.0), "00_Terrain_And_Floors",
                           collision="NoCollision", material=_mat_cobble, affect_nav=False)

    # 环码头开阔海面（500m x 500m 消除地平线尽头截断，禁碰撞与导航）
    spawn_box("Env_Ocean_Water", unreal.Vector(0, 0, -100), (50000, 50000, 40),
              "00_Terrain_And_Floors", material=_mat_ocean_dusk or _mat_water,
              collision="NoCollision", affect_nav=False)

    # 码头木桩与护沿石柱（布置在可行走区域边缘外侧，不影响导航体素）
    piling_coords = [
        (-1225, -800), (-1225, -400), (-1225, 0), (-1225, 400), (-1225, 800),
        (-900, -925), (-450, -925), (0, -925), (450, -925), (900, -925), (1200, -925),
    ]
    for idx, (px, py) in enumerate(piling_coords):
        spawn_box("Env_PierPiling_%02d" % idx, unreal.Vector(px, py, -35), (45, 45, 130),
                  "00_Terrain_And_Floors", mesh=_cylinder, material=_mat_cw_wood, affect_nav=False)

    # 高台 9m x 6m，顶面 Z=200（X: 600..1500，标准高台触发 +2 远程高地）-> 磨损木质栈桥甲板
    spawn_box("Platform_HighGround", unreal.Vector(1050, 0, 150), (900, 600, 100), "01_Elevation_And_Links", material=_mat_cw_wood)
    # 高台顶面木栈道贴片（无碰撞，脚踏面仍是下面的碰撞盒）
    if _cw_mesh.get("floor_wood"):
        for idx, (px, py) in enumerate([(850, 0), (1250, 0)]):
            spawn_deco("Env_PlatformDeck_%02d" % idx, "floor_wood_dark", unreal.Vector(px, py, 0),
                       target_size=(400.0, 400.0, 15.0), bottom_z=185.1,
                       folder="01_Elevation_And_Links")
    for idx, (px, py) in enumerate([(640, -260), (640, 260), (1460, -260), (1460, 260)]):
        spawn_box("Env_HighGroundPiling_%02d" % idx, unreal.Vector(px, py, 50), (40, 40, 100),
                  "01_Elevation_And_Links", mesh=_cylinder, material=_mat_cw_wood, affect_nav=False)

    # 4 级木质台阶：一阶占一格，踏面 150×300cm，阶高 45cm（<= MaxStepUpCm 60，直接跨步不需爬坡代价）。
    # 旧实现是 4 级 60cm 宽的台阶（X=390/450/510/570）：60cm 与 150cm 网格不同拍，只有 2 个踏面
    # 落在格心（Z=45/135），Z=90/180 两阶在格子世界里根本不存在，且台阶自身还会把邻格烘死。
    # 现在按格心布置：X=75/225/375/525（每格一个踏面），第 4 阶 Z=180 与高台 Z=200 只差 20cm。
    for index, step_center_x in enumerate([75.0, 225.0, 375.0, 525.0]):
        top_z = 45 * (index + 1)
        spawn_box("Stair_Step_%02d" % index, unreal.Vector(step_center_x, 0, top_z / 2.0), (150, 300, top_z),
                  "01_Elevation_And_Links", material=_mat_cw_wood)

    # 北侧海关仓库外墙（CausalWorld 4m 石墙段，沿 Y=1040 在网格外缘；无碰撞装饰）
    if _cw_mesh.get("wall"):
        for idx, wx in enumerate([-1200, -800, -400, 0, 400, 800, 1200]):
            spawn_deco("Env_WarehouseWall_%02d" % idx, "wall", unreal.Vector(wx, 1040, 0),
                       bottom_z=0.0, folder="00_Terrain_And_Floors")
        for idx, wy in enumerate([-300, 100, 500, 640]):
            spawn_deco("Env_DockBackdrop_E_%02d" % idx, "wall", unreal.Vector(1540, wy, 0),
                       yaw=90.0, bottom_z=0.0, folder="00_Terrain_And_Floors")
    elif _mesh_wall_400:
        for idx, wx in enumerate([-1200, -800, -400, 0, 400, 800, 1200]):
            spawn_prop("Env_WarehouseWall_%02d" % idx, _mesh_wall_400, unreal.Vector(wx, 1040, 0),
                       unreal.Rotator(0, 0, 0), unreal.Vector(1.0, 1.0, 1.0), "00_Terrain_And_Floors",
                       collision="NoCollision", material=_mat_brick, affect_nav=False)
        for idx, wy in enumerate([-300, 100, 500, 640]):
            spawn_prop("Env_DockBackdrop_E_%02d" % idx, _mesh_wall_400, unreal.Vector(1540, wy, 0),
                       make_rot(yaw=90.0), unreal.Vector(1.0, 1.0, 1.0), "00_Terrain_And_Floors",
                       collision="NoCollision", material=_mat_brick, affect_nav=False)
    else:
        spawn_box("Env_WarehouseWall_Mid", unreal.Vector(150, 1040, 160), (2700, 60, 320), "00_Terrain_And_Floors", material=_mat_brick, affect_nav=False)

    # 海岸礁石（CausalWorld 废墟堆）、枯树与值班桌椅
    spawn_deco("Env_CoastalRock_01", "rubble", unreal.Vector(-1550, -1100, 0), yaw=25.0,
               target_size=(700.0, 300.0, 250.0), bottom_z=-95.0, folder="00_Terrain_And_Floors")
    spawn_deco("Env_CoastalRock_02", "rubble", unreal.Vector(250, -1250, 0), yaw=110.0,
               target_size=(600.0, 260.0, 220.0), bottom_z=-100.0, folder="00_Terrain_And_Floors")
    spawn_deco("Env_DeadTree_01", "tree", unreal.Vector(-1120, 810, 0), yaw=40.0,
               target_height=280.0, bottom_z=0.0, folder="00_Terrain_And_Floors")
    spawn_deco("Env_GuardTable_01", "table", unreal.Vector(-480, 790, 0), yaw=15.0,
               bottom_z=0.0, folder="00_Terrain_And_Floors")
    spawn_deco("Env_GuardChair_01", "chair", unreal.Vector(-565, 742, 0), yaw=232.0,
               bottom_z=0.0, folder="00_Terrain_And_Floors")
    spawn_deco("Env_GuardStool_01", "stool", unreal.Vector(-428, 728, 0), yaw=12.0,
               bottom_z=0.0, folder="00_Terrain_And_Floors")
    spawn_deco("Env_TableCandle_01", "candle", unreal.Vector(-505, 790, 0), target_height=30.0,
               bottom_z=100.0, folder="00_Terrain_And_Floors")
    spawn_deco("Env_TableBottle_01", "bottle_brown", unreal.Vector(-452, 812, 0), yaw=20.0,
               target_height=32.0, bottom_z=100.0, folder="00_Terrain_And_Floors")
    spawn_deco("Env_TableBottle_02", "bottle_green", unreal.Vector(-438, 786, 0), yaw=-15.0,
               target_height=29.0, bottom_z=100.0, folder="00_Terrain_And_Floors")
    spawn_deco("Env_GuardShelf_01", "shelf", unreal.Vector(-930, 950, 0), yaw=0.0,
               target_size=(150.0, 75.0, 60.0), bottom_z=120.0, folder="00_Terrain_And_Floors")

    # 阵营视觉编码：蓝旗（调查员出生侧）/ 红旗（守卫值班侧），挂在北墙内侧
    spawn_deco("Env_Banner_PartyBlue", "banner_blue", unreal.Vector(-1120, 984, 0), yaw=180.0,
               bottom_z=60.0, folder="00_Terrain_And_Floors")
    spawn_deco("Env_Banner_GuardRed", "banner_red", unreal.Vector(-760, 984, 0), yaw=180.0,
               bottom_z=60.0, folder="00_Terrain_And_Floors")
    spawn_deco("Env_Banner_GuardRed_E", "banner_red", unreal.Vector(200, 984, 0), yaw=180.0,
               bottom_z=60.0, folder="00_Terrain_And_Floors")

    # 墙边散置木桶/酒桶（无碰撞，避开可行走格心）
    spawn_deco("Env_SupplyBarrel_01", "barrel", unreal.Vector(-1210, 930, 0), yaw=30.0,
               bottom_z=0.0, folder="00_Terrain_And_Floors")
    spawn_deco("Env_SupplyBarrel_02", "barrel_large", unreal.Vector(1400, -760, 0), yaw=-20.0,
               target_height=120.0, bottom_z=0.0, folder="00_Terrain_And_Floors")
    spawn_deco("Env_SupplyKeg_01", "keg", unreal.Vector(470, 940, 0), yaw=80.0,
               target_height=110.0, bottom_z=0.0, folder="00_Terrain_And_Floors")
    log("港口石板地面、海面、仓库围墙与木质高台完成（CausalWorld 资产）")


def build_cover():
    # 占格契约：掩体中心必须落在格心、足迹 <= 150cm，一个掩体只占一格。
    # 旧摆法（X=-300 / 150 / -750 等）正好压在格线上，120cm 的箱子把周围 2×2 共 4 格都烘成
    # 不可走（实测 4 格/个），玩家看到的是"箱子旁边一大片走不了的空地"。
    # 网格/掩体等级仍由碰撞代理盒决定（游戏内隐藏），视觉替换为 CausalWorld 箱桶。
    for index, y in enumerate([-525.0, 525.0]):
        proxy = spawn_box("Cover_Half_%02d" % index, unreal.Vector(-225, y, 50), (120, 120, 100),
                          "02_Cover_And_Destructibles", material=_mat_wood_oak)
        mark_no_walk_surface(proxy, "Cover_Half")
        hide_in_game(proxy)
        spawn_deco("Cover_Half_Box_%02d" % index, "box_small" if index == 0 else "box_large",
                   unreal.Vector(-225, y, 0), yaw=18.0 if index == 0 else -22.0,
                   target_size=(120.0, 120.0, 100.0), bottom_z=0.0,
                   folder="02_Cover_And_Destructibles")
    # 四分之三掩体（顶面 155cm）-> 叠箱
    proxy = spawn_box("Cover_ThreeQuarter_00", unreal.Vector(75, -525, 77.5), (120, 120, 155),
                      "02_Cover_And_Destructibles", material=_mat_wood_pine)
    mark_no_walk_surface(proxy, "Cover_ThreeQuarter")
    hide_in_game(proxy)
    spawn_deco("Cover_ThreeQuarter_Crates", "crates", unreal.Vector(75, -525, 0), yaw=-12.0,
               target_size=(140.0, 140.0, 155.0), bottom_z=0.0,
               folder="02_Cover_And_Destructibles")
    # 全掩体石砖墙（>=220cm）：厚 120cm（<= 一格），长 600cm 恰好 4 格，只占一整列 4 格，
    # 不再像旧版 40cm 薄墙那样跨在格线上、把两侧各一列都判死。
    proxy = spawn_box("Cover_Full_Wall_00", unreal.Vector(-675, 0, 120), (120, 600, 240),
                      "02_Cover_And_Destructibles", material=_mat_brick)
    mark_no_walk_surface(proxy, "Cover_Full_Wall")
    hide_in_game(proxy)
    # CausalWorld 矮墙两段（4m + 2m）叠两层 = 6m 长 / 2.2m 高，沿 Y 轴布置
    for layer, layer_z in enumerate([0.0, 110.0]):
        spawn_deco("Cover_Full_Wall_A_%d" % layer, "barrier", unreal.Vector(-675, -100, 0), yaw=90.0,
                   bottom_z=layer_z, folder="02_Cover_And_Destructibles")
        spawn_deco("Cover_Full_Wall_B_%d" % layer, "barrier_half", unreal.Vector(-675, 200, 0), yaw=90.0,
                   bottom_z=layer_z, folder="02_Cover_And_Destructibles")
    log("掩体分级完成（按格心对齐，1 掩体 = 1 格；视觉已换 CausalWorld 箱桶/石墙）")


def build_difficult_terrain():
    """泥泞洼地：通往铁门的必经地面上的一处积水，进入该格消耗双倍移动力。

    分两层实现，互不干扰：
      1. 可视地表：4cm 厚的薄水片，NoCollision —— 只负责"看起来踩进了水里"，
         不进碰撞、不影响 NavMesh，也不会被网格烘焙当成新的站立面。
      2. 语义标记：ATCDifficultTerrainZone（盒体同样 NoCollision），由网格子系统在烘焙后
         反查归属格并置 bDifficultTerrain，寻路与可达范围据此把进入代价 ×2。
    """
    puddle_center = unreal.Vector(600, 500, 0)
    puddle_size = (450, 300)

    spawn_box("Env_MudPuddle_00", unreal.Vector(puddle_center.x, puddle_center.y, 2),
              (puddle_size[0], puddle_size[1], 4), "00_Terrain_And_Floors",
              material=_mat_mud_puddle or _mat_water, collision="NoCollision", affect_nav=False)

    zone = actor_subsystem.spawn_actor_from_class(CLS_DIFFICULT_ZONE,
                                                  unreal.Vector(puddle_center.x, puddle_center.y, 50),
                                                  unreal.Rotator(0, 0, 0))
    zone.set_actor_label("DifficultZone_MudPuddle")
    zone.set_folder_path("03_Volumes_And_Lighting")
    zone.set_editor_property("bMarkDifficult", True)
    # 盒体默认半长 (225,150,100) = 450x300x200，正好盖住水片；Z 覆盖地面层
    zone.set_actor_scale3d(unreal.Vector(1.0, 1.0, 1.0))
    log("困难地形（泥泞洼地）完成：可视水片 + 语义标记区")


def build_destructibles():
    # 可破坏油桶（交互物 + CausalWorld 木桶），落在格心，占地 1 格
    ensure_box_collision(CW["barrel"])
    barrel = spawn_entity(CLS_INTERACTABLE, "Prop_OilBarrel_01",
                          ground(unreal.Vector(375, -525, 0)), "02_Cover_And_Destructibles", "Prop_OilBarrel_01")
    if _cw_mesh.get("barrel"):
        barrel.mesh_component.set_static_mesh(_cw_mesh["barrel"])
    barrel.mesh_component.set_collision_profile_name("BlockAll")
    barrel.set_actor_scale3d(unreal.Vector(1.15, 1.15, 1.15))
    mark_no_walk_surface(barrel, "Prop_OilBarrel")
    barrel.set_editor_property("bIsLocked", False)
    barrel.set_editor_property("ObjectHP", 12)
    barrel.set_editor_property("DisplayName", unreal.Text("生锈的油桶"))

    # 补给箱（可搜刮容器 Cont_Supply_01），格心对齐并避开 Y=-900 地板边缘
    ensure_box_collision(CW["box_large"])
    crate = spawn_entity(CLS_INTERACTABLE, "Cont_Supply_01",
                         ground(unreal.Vector(-225, -675, 0)), "04_Gameplay_Entities", "Cont_Supply_01")
    if _cw_mesh.get("box_large"):
        crate.mesh_component.set_static_mesh(_cw_mesh["box_large"])
    crate.mesh_component.set_collision_profile_name("BlockAll")
    crate.set_actor_scale3d(unreal.Vector(0.9, 0.9, 0.9))
    mark_no_walk_surface(crate, "Cont_Supply")
    crate.set_editor_property("bIsLocked", False)
    crate.set_editor_property("LootContainerId", unreal.Name("Cont_Supply_01"))
    crate.set_editor_property("DisplayName", unreal.Text("补给箱"))
    log("可破坏物与容器完成（CausalWorld 桶/箱）")


def build_doors():
    # 可撬侧门（白色路径：SleightOfHand DC 13）
    side_door = spawn_entity(CLS_DOOR, "Door_Side_01",
                             ground(unreal.Vector(-900, 700, 0)), "04_Gameplay_Entities", "Door_Side_01")
    if _cw_mesh.get("box_large"):
        side_door.mesh_component.set_static_mesh(_cw_mesh["box_large"])
        side_door.mesh_component.set_material(0, _mat_cw_wood)
    # 视觉门扇：15cm 厚 / 120cm 宽 / 220cm 高；门体不参与导航与碰撞（通行由事实与网格负责）
    side_door.mesh_component.set_collision_profile_name("NoCollision")
    try:
        side_door.mesh_component.set_editor_property("can_ever_affect_navigation", False)
    except Exception:
        pass
    side_door.set_actor_scale3d(unreal.Vector(0.1, 0.8, 1.467))
    side_door.set_editor_property("bIsLocked", True)
    side_door.set_editor_property("bAllowLockpick", True)
    side_door.set_editor_property("LockDC", 13)
    side_door.set_editor_property("UnlockFact", unreal.Name("DockSideDoor_Open"))
    side_door.set_editor_property("DisplayName", unreal.Text("码头侧门"))
    side_door.set_lock_skill_by_name("Skill.SleightOfHand")

    # 侧门两侧石柱装饰（不挡通行、NavMesh 与点击）
    for idx, dy in enumerate((-90, 90)):
        spawn_deco("Env_SideDoorPost_%02d" % idx, "pillar", unreal.Vector(-900, 700 + dy, 0),
                   target_size=(40.0, 40.0, 240.0), bottom_z=0.0, folder="04_Gameplay_Entities")

    # 主线铁门（防逃课：禁撬，必须钥匙；或由守卫口头放行 DockGate_Passed 直接通行——社交路线）
    gate = spawn_entity(CLS_DOOR, "Gate_Dock_01",
                        unreal.Vector(1000, 800, 0), "04_Gameplay_Entities", "Gate_Dock_01")
    if _cw_mesh.get("gate"):
        gate.mesh_component.set_static_mesh(_cw_mesh["gate"])
        gate.set_actor_rotation(make_rot(yaw=90.0), False)
        gate.set_actor_scale3d(unreal.Vector(0.5, 0.4, 1.18))
    else:
        gate.mesh_component.set_static_mesh(_cube)
        if _mat_steel:
            gate.mesh_component.set_material(0, _mat_steel)
        gate.set_actor_scale3d(unreal.Vector(0.2, 2.0, 2.6))
    # 门体只做视觉（不参与导航/碰撞：避免闭门状态把出发区 NavMesh 与网格烘死）
    gate.mesh_component.set_collision_profile_name("NoCollision")
    try:
        gate.mesh_component.set_editor_property("can_ever_affect_navigation", False)
    except Exception:
        pass
    gate.set_editor_property("bIsLocked", True)
    gate.set_editor_property("bAllowLockpick", False)
    gate.set_editor_property("RequiredKeyId", unreal.Name("Key_DockGate"))
    gate.set_editor_property("UnlockFact", unreal.Name("DockGate_Open"))
    gate.set_editor_property("AdditionalUnlockFacts", [unreal.Name("DockGate_Passed")])
    gate.set_editor_property("DisplayName", unreal.Text("码头铁门"))

    # 铁门门柱
    for idx, dy in enumerate((-135, 135)):
        spawn_deco("Env_GatePillar_%02d" % idx, "pillar", unreal.Vector(1000, 800 + dy, 0),
                   target_size=(60.0, 60.0, 290.0), bottom_z=0.0, folder="04_Gameplay_Entities")
    log("门禁完成（侧门可撬 / 铁门禁撬 / 放行可通行；门扇为 CausalWorld 视觉件）")


def build_exit():
    """铁门东侧的角落围成"门内区域"，唯一入口是铁门本身；出口触发区给出切片真正的终点。

    没有这一步时铁门只是敞开码头上的一个孤立道具，两侧都能绕行，开门后也没有任何后续。
    """
    # 南侧围栏：沿格线 Y=750 铺（不切入战斗格中心，烘焙格数保持不变），从门扇东沿接到地板东缘。
    # 门扇南端（Y=700）到围栏（Y=740）之间留 40cm，窄于角色胶囊，NavMesh 也不会生成，实际不可通行。
    spawn_box("Env_ExitFence_00", unreal.Vector(1105, 750, 130), (190, 20, 260),
              "04_Gameplay_Entities", material=_mat_wood_oak)
    # 门缝装饰柱（无碰撞）：补上视觉上的 40cm 缝，不让围栏看起来"漏了一截"
    spawn_box("Env_ExitFencePost_00", unreal.Vector(1000, 720, 130), (40, 40, 260),
              "04_Gameplay_Entities", material=_mat_wood_oak, collision="NoCollision", affect_nav=False)

    # 出口触发区：小队成员进入且 DockGate_Open 成立即通关
    exit_zone = spawn_entity(CLS_EXIT_ZONE, "Exit_DockGate",
                             unreal.Vector(1100, 825, 90), "04_Gameplay_Entities", "Exit_DockGate")
    exit_zone.set_editor_property("DisplayName", unreal.Text("码头闸口"))
    exit_zone.set_editor_property("RequiredFact", unreal.Name("DockGate_Open"))
    exit_zone.set_editor_property("CompletionFact", unreal.Name("VS_DockGate_Cleared"))
    try:
        exit_zone.trigger_box.set_box_extent(unreal.Vector(100.0, 75.0, 90.0))
    except Exception as exc:  # noqa: BLE001
        log("出口触发盒尺寸设置告警：%s" % exc)
    log("出口区完成（围栏 + 触发区 Exit_DockGate）")


def build_volumes_and_lighting():
    grid_volume = actor_subsystem.spawn_actor_from_class(CLS_GRID_VOLUME, unreal.Vector(0, 0, 150), unreal.Rotator(0, 0, 0))
    grid_volume.set_actor_label("GridVolume_Dockyard")
    grid_volume.set_folder_path("03_Volumes_And_Lighting")
    grid_volume.set_actor_scale3d(unreal.Vector(13.0, 10.0, 3.0))
    grid_volume.set_editor_property("bAutoBuildOnBeginPlay", True)

    nav_volume = actor_subsystem.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector(0, 0, 300), unreal.Rotator(0, 0, 0))
    nav_volume.set_actor_label("NavMeshBounds_Dockyard")
    nav_volume.set_folder_path("03_Volumes_And_Lighting")
    nav_volume.set_actor_scale3d(unreal.Vector(26.0, 20.0, 6.0))

    sun_rotation = unreal.Rotator()
    sun_rotation.pitch = -50.0   # 向下照射，否则地面完全无光
    sun_rotation.yaw = 35.0
    sun_rotation.roll = 0.0

    light = actor_subsystem.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 1200), sun_rotation)
    light.set_actor_label("Light_Directional")
    light.set_folder_path("03_Volumes_And_Lighting")
    # 关键：不烘焙光照贴图，光源必须是 Movable，否则运行时全黑
    try:
        light.get_component_by_class(unreal.DirectionalLightComponent).set_mobility(unreal.ComponentMobility.MOVABLE)
    except Exception as exc:  # noqa: BLE001
        log("方向光 Mobility 设置告警：%s" % exc)

    sky = actor_subsystem.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 600), unreal.Rotator(0, 0, 0))
    sky.set_actor_label("Light_Sky")
    sky.set_folder_path("03_Volumes_And_Lighting")

    atmosphere = actor_subsystem.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    atmosphere.set_actor_label("SkyAtmosphere")
    atmosphere.set_folder_path("03_Volumes_And_Lighting")
    # 黄昏化：默认 Rayleign 散射把天顶压得很亮（正午蓝），远景海面因此发白。
    # 降瑞利系数 + 略增米氏 -> 天更低更沉，配合暖色直射光形成黄昏轮廓光。
    try:
        atmo_comp = atmosphere.get_component_by_class(unreal.SkyAtmosphereComponent)
        atmo_comp.set_editor_property("rayleigh_scattering_scale", 0.28)
        atmo_comp.set_editor_property("mie_scattering_scale", 0.85)
    except Exception as exc:  # noqa: BLE001
        log("[Sky] SkyAtmosphere 黄昏化设置告警：%r" % exc)

    try:
        sky_component = sky.get_component_by_class(unreal.SkyLightComponent)
        sky_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        # ---- HDRI 补光（2026-12-07）----
        # Interchange 把 CausalWorld 的 1k HDRI 直接导入成了 TextureCube（HDR 压缩、线性 sRGB），
        # 因此可以原样交给 SkyLight 的 cubemap，用真实黄昏环境光而不是"实时捕获天空"那套纯色天光。
        # 实时捕获会持续重算场景亮度（换装后容易整体发灰、且吃 GPU），这里改指定 cubemap。
        use_hdri = False
        try:
            hdri = unreal.EditorAssetLibrary.load_asset(HDRI_CUBEMAP)
        except Exception:
            hdri = None
        if hdri is not None:
            try:
                sky_component.set_editor_property("cubemap", hdri)
                # 枚举名随版本变化，两种写法都试一遍；都不认就只靠 cubemap 自动推断源类型
                for enum_name in ("SLS_SPECIFIED_CUBEMAP", "SPECIFIED_CUBEMAP"):
                    enum_value = getattr(unreal.SkyLightSourceType, enum_name, None)
                    if enum_value is not None:
                        sky_component.set_editor_property("source_type", enum_value)
                        break
                use_hdri = True
                log("[Sky] HDRI cubemap 已接管天光：%s" % HDRI_CUBEMAP.split("/")[-1])
            except Exception as exc:  # noqa: BLE001
                log("[Sky] HDRI 接入失败，回退实时捕获：%r" % exc)
        try:
            sky_component.set_editor_property("real_time_capture", not use_hdri)
            # 下半球不补黑：海面与地形自身会反馈亮度，补黑会让码头边缘出现一条"漂浮"过渡
            sky_component.set_editor_property("lower_hemisphere_is_black", False)
            sky_component.set_intensity(0.62 if use_hdri else 0.35)
        except Exception:
            pass
        light_component = light.get_component_by_class(unreal.DirectionalLightComponent)
        light_component.set_intensity(3.0)
        # 夕阳偏暖：冷色环境光（HDRI 天光）配暖直射，木石才不会一律发灰发粉
        light_component.set_light_color(unreal.LinearColor(1.0, 0.86, 0.68, 1.0))
    except Exception:
        pass

    # 指数高度雾：平滑海天过渡，消除远方地平线硬切边（中世纪黄昏微雾）
    fog = actor_subsystem.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    fog.set_actor_label("HeightFog_Harbor")
    fog.set_folder_path("03_Volumes_And_Lighting")
    try:
        fog_comp = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
        # 密度略增 + 散射色压暗（旧值 0.32/0.40/0.52 是"正午霾"，黄昏远景应更暗更青）
        fog_comp.set_fog_density(0.022)
        fog_comp.set_fog_inscattering_color(unreal.LinearColor(0.115, 0.145, 0.215, 1.0))
    except Exception:
        pass

    # 码头仓库墙灯：CausalWorld 吊灯 + 暖色点光源（Movable 无需光照烘焙）
    lantern_spots = [(-750, 1005, 220), (-150, 1005, 220), (450, 1005, 220)]
    for idx, (lx, ly, lz) in enumerate(lantern_spots):
        spawn_deco("Env_DockLamp_%02d" % idx, "lantern_hang", unreal.Vector(lx, 1002, 0), yaw=0.0,
                   target_size=(55.0, 55.0, 120.0), bottom_z=215.0, folder="03_Volumes_And_Lighting")
        pt = actor_subsystem.spawn_actor_from_class(unreal.PointLight, unreal.Vector(lx, ly - 35, lz - 25), unreal.Rotator(0, 0, 0))
        pt.set_actor_label("Light_Lantern_%02d" % idx)
        pt.set_folder_path("03_Volumes_And_Lighting")
        try:
            pt_comp = pt.get_component_by_class(unreal.PointLightComponent)
            pt_comp.set_mobility(unreal.ComponentMobility.MOVABLE)
            pt_comp.set_intensity(11.0)
            pt_comp.set_attenuation_radius(520.0)
            pt_comp.set_light_color(unreal.LinearColor(1.0, 0.70, 0.36, 1.0))
        except Exception:
            pass

    # 铁门前的落地灯（落地灯笼 + 点光源）
    spawn_deco("Env_DockLamp_03", "lantern_stand", unreal.Vector(960, 670, 0), yaw=15.0,
               target_height=120.0, bottom_z=0.0, folder="03_Volumes_And_Lighting")
    pt = actor_subsystem.spawn_actor_from_class(unreal.PointLight, unreal.Vector(960, 670, 100), unreal.Rotator(0, 0, 0))
    pt.set_actor_label("Light_Lantern_03")
    pt.set_folder_path("03_Volumes_And_Lighting")
    try:
        pt_comp = pt.get_component_by_class(unreal.PointLightComponent)
        pt_comp.set_mobility(unreal.ComponentMobility.MOVABLE)
        pt_comp.set_intensity(9.0)
        pt_comp.set_attenuation_radius(450.0)
        pt_comp.set_light_color(unreal.LinearColor(1.0, 0.68, 0.34, 1.0))
    except Exception:
        pass

    log("体积与灯光完成（含 SkyAtmosphere 实时天光 + 海港微雾 + CausalWorld 吊灯/落地灯 + 曝光校正）")

    # 无界后处理：压曝光 + 去饱和/冷色/暗角，统一 Low-Poly 道具与写实角色的色差
    post = actor_subsystem.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 300), unreal.Rotator(0, 0, 0))
    post.set_actor_label("PostProcess_Exposure")
    post.set_folder_path("03_Volumes_And_Lighting")
    post.set_editor_property("unbound", True)
    try:
        settings = post.get_editor_property("settings")
        settings.set_editor_property("override_auto_exposure_bias", True)
        settings.set_editor_property("auto_exposure_bias", -1.65)
        # 风格统一配方（CausalWorld 指南）：去饱和 0.25~0.35 / 冷色 / 暗角 0.35
        try:
            settings.set_editor_property("override_color_saturation", True)
            settings.set_editor_property("color_saturation", unreal.Vector4(0.62, 0.62, 0.62, 1.0))
            settings.set_editor_property("override_color_contrast", True)
            settings.set_editor_property("color_contrast", unreal.Vector4(1.10, 1.10, 1.10, 1.0))
            # 16-bit 调色板资产本身偏亮：用 Color Gain 压暗约 35%，压出黄昏石港的层次
            settings.set_editor_property("override_color_gain", True)
            settings.set_editor_property("color_gain", unreal.Vector4(0.74, 0.745, 0.775, 1.0))
            # WhiteTemp 单位是开尔文（默认 6500）；5200 偏冷，不能写 -0.12（会变成极端蓝）
            settings.set_editor_property("override_white_temp", True)
            settings.set_editor_property("white_temp", 5200.0)
            settings.set_editor_property("override_vignette_intensity", True)
            settings.set_editor_property("vignette_intensity", 0.50)
        except Exception as grade_exc:  # noqa: BLE001
            log("色调分级设置告警：%r" % grade_exc)
        post.set_editor_property("settings", settings)
    except Exception as exc:  # noqa: BLE001
        log("后处理曝光设置告警：%s" % exc)


def build_entities():
    # 4 个 Co-op 出生点，两两中心距 >= 165cm
    offsets = [(-1080, -520), (-1080, 520), (-900, -520), (-900, 520)]
    for index, (x, y) in enumerate(offsets):
        start = actor_subsystem.spawn_actor_from_class(unreal.PlayerStart, ground(unreal.Vector(x, y, 0), 96.0),
                                                       unreal.Rotator(0, 0, 0))
        start.set_actor_label("CoopStart_%d" % index)
        start.set_folder_path("04_Gameplay_Entities")
        start.set_editor_property("tags", [unreal.Name("CoopStart_%d" % index)])

    # 2 名小队成员（调查员 + 牧师），2 名守卫（地面 + 高台弩手）
    party_specs = [("Party_Investigator", (-1080, -260), 0), ("Party_Cleric", (-1080, 260), 1)]
    for entity_id, (x, y), player_index in party_specs:
        character = spawn_entity(CLS_PARTY, entity_id, ground(unreal.Vector(x, y, 0), 96.0),
                                 "04_Gameplay_Entities", entity_id)
        character.set_editor_property("AssignedPlayerIndex", player_index)
        character.set_editor_property("DefaultPlayerIndex", player_index)

    # 守卫：NPC_DockGuard_01 挂垂直切片对话（缺 DialogueScriptPath 时"交谈"动词不会出现，
    # 历史 bug：对话资产已导入但关卡没接线，实机永远无法触发 DE 对话闭环）
    guard_specs = [
        ("NPC_DockGuard_01", (-150, 0), "/Game/Dialogue/D_VS_GateGuard.D_VS_GateGuard"),
        ("NPC_DockGuard_02", (1050, 0), ""),
    ]
    for entity_id, (x, y), dialogue_path in guard_specs:
        guard = spawn_entity(CLS_NPC, entity_id, ground(unreal.Vector(x, y, 0), 96.0),
                             "04_Gameplay_Entities", entity_id)
        if dialogue_path:
            guard.set_editor_property("DialogueScriptPath", dialogue_path)

    log("出生点与角色完成")


def build_probe_cameras():
    probes = [
        ("Probe_01_NavMeshFollow", unreal.Vector(-1500, -900, 900), unreal.Vector(-300, 0, 100)),
        ("Probe_02_DialogueWhiteLock", unreal.Vector(-650, -950, 520), unreal.Vector(-250, -150, 100)),
        ("Probe_03_GridSnap", unreal.Vector(0, 0, 1400), unreal.Vector(0, 0, 0)),
        ("Probe_04_HeightLOS", unreal.Vector(200, -750, 650), unreal.Vector(800, 0, 130)),
        ("Probe_05_CorpseLoot", unreal.Vector(500, 550, 650), unreal.Vector(-150, -100, 80)),
        ("Probe_06_ExploreResume", unreal.Vector(1250, 900, 880), unreal.Vector(720, 100, 130)),
        # 出口区：铁门东侧围栏 + Exit_DockGate 触发区。旧 6 机位全部对着码头中央/高台，
        # 出口与围栏从未被任何机位覆盖（2026-12-06 记录的视觉盲区），故补第 7 机位。
        # 门扇是"X 向 20cm 厚、Y 向 200cm 宽"的板，正面朝西；机位必须从西侧正对门面，
        # 斜角看到的只是 20cm 侧边（第一版就栽在这），正面平视才能同时读到门扇、双侧门柱、
        # 背后围栏与门后出口空地。
        ("Probe_07_ExitGate", unreal.Vector(330, 800, 680), unreal.Vector(1120, 810, 110)),
    ]
    for name, location, target in probes:
        rotation = look_at(location, target)
        camera = actor_subsystem.spawn_actor_from_class(unreal.CameraActor, location, rotation)
        camera.set_actor_label(name)
        camera.set_folder_path("05_Probe_Cameras")
        camera.set_editor_property("tags", [unreal.Name("ProbeCamera"), unreal.Name(name)])
    log("6 个固定探针机位完成")


def save_level_with_retry(attempts=3):
    """保存关卡并核验落盘。

    2026-12-07 实测踩坑：隐藏桌面上如果还有残留的编辑器进程（os._exit 后没真正退出）或
    杀毒/索引服务正在扫 Content，SavePackage 把 .umap 移到 Saved/*.tmp 时会拿到
    Error Code 32（共享冲突），重试 10 次仍失败——而那 10 次重试只隔 5 秒。
    这里用「文件修改时间是否变化」判真伪，最多重试 3 轮，失败就明确报错。
    """
    level_file = os.path.join(unreal.Paths.project_content_dir(), "Maps", "L_VS_DockyardGate.umap")
    before = os.path.getmtime(level_file) if os.path.exists(level_file) else 0.0
    for attempt in range(1, attempts + 1):
        level_subsystem.save_current_level()
        time.sleep(1.5)
        after = os.path.getmtime(level_file) if os.path.exists(level_file) else 0.0
        if after > before:
            log("关卡已落盘（%.1f KB，第 %d 次尝试）" % (os.path.getsize(level_file) / 1024.0, attempt))
            return True
        log("!! 关卡保存未生效（第 %d/%d 次）：很可能是 .umap 被残留编辑器进程占用" % (attempt, attempts))
        time.sleep(2.0)
    raise RuntimeError("关卡保存失败：" + level_file)


def main():
    if _CW_MISSING:
        log("[CW] 缺失资产：%s（对应位置回退 StarterContent/白盒）" % ", ".join(_CW_MISSING))
    else:
        log("[CW] CausalWorld 环境资产全部就绪（%d 项）" % len(CW))
    ensure_level()
    build_terrain()
    build_cover()
    build_difficult_terrain()
    build_destructibles()
    build_doors()
    build_exit()
    build_volumes_and_lighting()
    build_entities()
    build_probe_cameras()
    # 核验分级材质真的挂上了（历史上踩过"静默返回 None，看起来像没改"的坑）
    used_graded, used_raw = 0, 0
    sample = []
    for act in actor_subsystem.get_all_level_actors():
        if act.get_class().get_name() != "StaticMeshActor":
            continue
        comp = act.static_mesh_component
        if comp.get_num_materials() == 0:
            continue
        mat = comp.get_material(0)
        mat_path = mat.get_path_name() if mat else ""
        if "_Graded" in mat_path:
            used_graded += 1
            if len(sample) < 3:
                sample.append("%s→%s" % (act.get_actor_label(), mat_path.split("/")[-1].split(".")[0]))
        else:
            used_raw += 1
    log("[Grade] 分级材质：%d 个 Actor 已套用 / %d 个未套用（%s）"
        % (used_graded, used_raw, "; ".join(sample)))

    save_level_with_retry()
    log("烘焙完成：" + LEVEL_PATH)


main()
