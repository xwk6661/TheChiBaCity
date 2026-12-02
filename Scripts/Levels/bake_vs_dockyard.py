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
import unreal

LEVEL_PATH = "/Game/Maps/L_VS_DockyardGate"
MAP_CODE = "VS"

MESH_CUBE = "/Engine/BasicShapes/Cube.Cube"
MESH_CYLINDER = "/Engine/BasicShapes/Cylinder.Cylinder"
MESH_CONE = "/Engine/BasicShapes/Cone.Cone"
MAT_BASIC = "/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"
MAT_GRID = "/Engine/EngineMaterials/WorldGridMaterial.WorldGridMaterial"

actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)


_cube = unreal.EditorAssetLibrary.load_asset(MESH_CUBE)
_cylinder = unreal.EditorAssetLibrary.load_asset(MESH_CYLINDER)
_cone = unreal.EditorAssetLibrary.load_asset(MESH_CONE)
_mat = unreal.EditorAssetLibrary.load_asset(MAT_BASIC)
_grid_mat = unreal.EditorAssetLibrary.load_asset(MAT_GRID)


def load_class(path):
    """按 /Script/Module.Class 取类，避免依赖 unreal 模块属性名（引擎/插件类名不稳定）"""
    cls = unreal.load_class(None, path)
    if cls is None:
        raise RuntimeError("找不到类：" + path)
    return cls


CLS_GRID_VOLUME = load_class("/Script/TCGrid.TCGridVolume")
CLS_INTERACTABLE = load_class("/Script/TCInteraction.TCInteractableActor")
CLS_DOOR = load_class("/Script/TCInteraction.TCDoorActor")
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


def spawn_box(name, location, size_cm, folder, mesh=None, material=None):
    """axis-aligned box：size_cm = (X,Y,Z) 实际尺寸，pivot 在中心"""
    actor = actor_subsystem.spawn_actor_from_class(unreal.StaticMeshActor, location, unreal.Rotator(0, 0, 0))
    actor.set_actor_label(name)
    actor.set_folder_path(folder)
    comp = actor.static_mesh_component
    comp.set_static_mesh(mesh if mesh else _cube)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    comp.set_collision_profile_name("BlockAll")
    if material:
        comp.set_material(0, material)
    actor.set_actor_scale3d(unreal.Vector(size_cm[0] / 100.0, size_cm[1] / 100.0, size_cm[2] / 100.0))
    return actor


def spawn_entity(actor_class, entity_id, location, folder, label=None):
    actor = actor_subsystem.spawn_actor_from_class(actor_class, location, unreal.Rotator(0, 0, 0))
    actor.set_actor_label(label if label else entity_id)
    actor.set_folder_path(folder)
    actor.set_entity_id_from_string(entity_id)
    return actor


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
    # 主地面 24m x 18m，顶面 Z=0
    spawn_box("Floor_Main", unreal.Vector(0, 0, -50), (2400, 1800, 100), "00_Terrain_And_Floors", material=_grid_mat)
    # 高台 6m x 4m，顶面 Z=200（标准高台，触发 +2 远程高地）
    spawn_box("Platform_HighGround", unreal.Vector(1050, 0, 150), (900, 600, 100), "01_Elevation_And_Links", material=_grid_mat)
    # 4 级台阶（每级 45cm，NavMesh 可攀爬），从 X=600 到 X=840
    step_x = [600, 660, 720, 780]
    for index, x in enumerate(step_x):
        top_z = 45 * (index + 1)
        spawn_box("Stair_Step_%02d" % index, unreal.Vector(x, 0, top_z / 2.0), (60, 300, top_z),
                  "01_Elevation_And_Links", material=_grid_mat)
    log("地形与高台完成")


def build_cover():
    # 半身掩体（顶面 100cm，落在 95~110 区间 -> Half Cover +2 AC）
    for index, y in enumerate([-450, 450]):
        spawn_box("Cover_Half_%02d" % index, unreal.Vector(-300, y, 50), (120, 120, 100),
                  "02_Cover_And_Destructibles", material=_grid_mat)
    # 四分之三掩体（顶面 155cm）
    spawn_box("Cover_ThreeQuarter_00", unreal.Vector(150, -600, 77.5), (120, 120, 155),
              "02_Cover_And_Destructibles", material=_grid_mat)
    # 全掩体砖墙（>=220cm）
    spawn_box("Cover_Full_Wall_00", unreal.Vector(-750, 0, 120), (40, 600, 240),
              "02_Cover_And_Destructibles", material=_grid_mat)
    log("掩体分级完成")


def build_destructibles():
    # 可破坏油桶（交互物 + 圆柱网格）
    # 圆柱默认中心 pivot，缩放后高 110cm -> 中心需抬高 55cm 才能落地
    barrel = spawn_entity(CLS_INTERACTABLE, "Prop_OilBarrel_01",
                          ground(unreal.Vector(300, -750, 0), 55.0), "02_Cover_And_Destructibles", "Prop_OilBarrel_01")
    barrel.mesh_component.set_static_mesh(_cylinder)
    barrel.mesh_component.set_collision_profile_name("BlockAll")
    barrel.set_actor_scale3d(unreal.Vector(0.8, 0.8, 1.1))
    barrel.set_editor_property("bIsLocked", False)
    barrel.set_editor_property("ObjectHP", 12)
    barrel.set_editor_property("DisplayName", unreal.Text("生锈的油桶"))

    # 补给箱（可搜刮容器 Cont_Supply_01）
    crate = spawn_entity(CLS_INTERACTABLE, "Cont_Supply_01",
                         ground(unreal.Vector(-300, -900, 0), 50.0), "04_Gameplay_Entities", "Cont_Supply_01")
    crate.set_actor_scale3d(unreal.Vector(1.1, 1.1, 1.0))
    crate.set_editor_property("bIsLocked", False)
    crate.set_editor_property("LootContainerId", unreal.Name("Cont_Supply_01"))
    crate.set_editor_property("DisplayName", unreal.Text("补给箱"))
    log("可破坏物与容器完成")


def build_doors():
    # 可撬侧门（白色路径：SleightOfHand DC 13）
    side_door = spawn_entity(CLS_DOOR, "Door_Side_01",
                             ground(unreal.Vector(-900, 700, 0), 110.0), "04_Gameplay_Entities", "Door_Side_01")
    side_door.set_actor_scale3d(unreal.Vector(0.15, 1.2, 2.2))
    side_door.set_editor_property("bIsLocked", True)
    side_door.set_editor_property("bAllowLockpick", True)
    side_door.set_editor_property("LockDC", 13)
    side_door.set_editor_property("UnlockFact", unreal.Name("DockSideDoor_Open"))
    side_door.set_editor_property("DisplayName", unreal.Text("码头侧门"))
    side_door.set_lock_skill_by_name("Skill.SleightOfHand")

    # 主线铁门（防逃课：禁撬，必须钥匙）
    gate = spawn_entity(CLS_DOOR, "Gate_Dock_01",
                        ground(unreal.Vector(1000, 800, 0), 130.0), "04_Gameplay_Entities", "Gate_Dock_01")
    gate.set_actor_scale3d(unreal.Vector(0.2, 2.0, 2.6))
    gate.set_editor_property("bIsLocked", True)
    gate.set_editor_property("bAllowLockpick", False)
    gate.set_editor_property("RequiredKeyId", unreal.Name("Key_DockGate"))
    gate.set_editor_property("UnlockFact", unreal.Name("DockGate_Open"))
    gate.set_editor_property("DisplayName", unreal.Text("码头铁门"))
    log("门禁完成（侧门可撬 / 铁门禁撬）")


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

    try:
        sky_component = sky.get_component_by_class(unreal.SkyLightComponent)
        sky_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        sky_component.set_editor_property("real_time_capture", True)
        sky_component.set_intensity(1.0)
        light_component = light.get_component_by_class(unreal.DirectionalLightComponent)
        light_component.set_intensity(10.0)
    except Exception as exc:  # noqa: BLE001
        log("灯光参数设置告警：%s" % exc)

    # 无界后处理：把自动曝光压一档，避免白盒全白、保留明暗层次
    post = actor_subsystem.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 300), unreal.Rotator(0, 0, 0))
    post.set_actor_label("PostProcess_Exposure")
    post.set_folder_path("03_Volumes_And_Lighting")
    post.set_editor_property("unbound", True)
    try:
        settings = post.get_editor_property("settings")
        settings.set_editor_property("override_auto_exposure_bias", True)
        settings.set_editor_property("auto_exposure_bias", -1.3)
        post.set_editor_property("settings", settings)
    except Exception as exc:  # noqa: BLE001
        log("后处理曝光设置告警：%s" % exc)

    log("体积与灯光完成（含 SkyAtmosphere 实时天光 + 曝光校正）")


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

    guard_specs = [("NPC_DockGuard_01", (-150, 0)), ("NPC_DockGuard_02", (1050, 0))]
    for entity_id, (x, y) in guard_specs:
        spawn_entity(CLS_NPC, entity_id, ground(unreal.Vector(x, y, 0), 96.0),
                     "04_Gameplay_Entities", entity_id)

    log("出生点与角色完成")


def build_probe_cameras():
    probes = [
        ("Probe_01_NavMeshFollow", unreal.Vector(-1500, -900, 900), unreal.Vector(-300, 0, 100)),
        ("Probe_02_DialogueWhiteLock", unreal.Vector(-1100, -500, 500), unreal.Vector(-900, 700, 110)),
        ("Probe_03_GridSnap", unreal.Vector(0, 0, 1400), unreal.Vector(0, 0, 0)),
        ("Probe_04_HeightLOS", unreal.Vector(250, -700, 700), unreal.Vector(900, 0, 120)),
        ("Probe_05_CorpseLoot", unreal.Vector(500, 500, 700), unreal.Vector(0, 0, 80)),
        ("Probe_06_ExploreResume", unreal.Vector(1200, 900, 1000), unreal.Vector(900, 0, 100)),
    ]
    for name, location, target in probes:
        rotation = look_at(location, target)
        camera = actor_subsystem.spawn_actor_from_class(unreal.CameraActor, location, rotation)
        camera.set_actor_label(name)
        camera.set_folder_path("05_Probe_Cameras")
        camera.set_editor_property("tags", [unreal.Name("ProbeCamera"), unreal.Name(name)])
    log("6 个固定探针机位完成")


def main():
    ensure_level()
    build_terrain()
    build_cover()
    build_destructibles()
    build_doors()
    build_volumes_and_lighting()
    build_entities()
    build_probe_cameras()
    level_subsystem.save_current_level()
    log("烘焙完成：" + LEVEL_PATH)


main()
