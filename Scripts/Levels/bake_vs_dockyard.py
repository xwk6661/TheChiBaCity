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
    # 主地面 24m x 18m 碰撞基底 + 400x400 标准 UV 石板铺砖（无纹理拉伸）
    spawn_box("Floor_Main", unreal.Vector(0, 0, -50), (2400, 1800, 100), "00_Terrain_And_Floors", material=_mat_cobble)
    if _mesh_floor_400:
        for ix, fx in enumerate([-1200, -800, -400, 0, 400, 800]):
            for iy, (fy, sy) in enumerate([(-900, 1.0), (-500, 1.0), (-100, 1.0), (300, 1.0), (700, 0.5)]):
                spawn_prop("Env_CobbleTile_%d_%d" % (ix, iy), _mesh_floor_400, unreal.Vector(fx, fy, 0.4),
                           unreal.Rotator(0, 0, 0), unreal.Vector(1.0, sy, 1.0), "00_Terrain_And_Floors",
                           collision="NoCollision", material=_mat_cobble, affect_nav=False)

    # 环码头开阔海面（500m x 500m 消除地平线尽头截断，禁碰撞与导航）
    spawn_box("Env_Ocean_Water", unreal.Vector(0, 0, -100), (50000, 50000, 40),
              "00_Terrain_And_Floors", material=_mat_water, collision="NoCollision", affect_nav=False)

    # 码头木桩与护沿石柱（布置在可行走区域边缘外侧，不影响导航体素）
    piling_coords = [
        (-1225, -800), (-1225, -400), (-1225, 0), (-1225, 400), (-1225, 800),
        (-900, -925), (-450, -925), (0, -925), (450, -925), (900, -925), (1200, -925),
    ]
    for idx, (px, py) in enumerate(piling_coords):
        spawn_box("Env_PierPiling_%02d" % idx, unreal.Vector(px, py, -35), (45, 45, 130),
                  "00_Terrain_And_Floors", mesh=_cylinder, material=_mat_wood_oak, affect_nav=False)

    # 高台 9m x 6m，顶面 Z=200（X: 600..1500，标准高台触发 +2 远程高地）-> 磨损木质栈桥甲板
    spawn_box("Platform_HighGround", unreal.Vector(1050, 0, 150), (900, 600, 100), "01_Elevation_And_Links", material=_mat_wood_deck)
    for idx, (px, py) in enumerate([(640, -260), (640, 260), (1460, -260), (1460, 260)]):
        spawn_box("Env_HighGroundPiling_%02d" % idx, unreal.Vector(px, py, 50), (40, 40, 100),
                  "01_Elevation_And_Links", mesh=_cylinder, material=_mat_wood_oak, affect_nav=False)

    # 4 级木质台阶：一阶占一格，踏面 150×300cm，阶高 45cm（<= MaxStepUpCm 60，直接跨步不需爬坡代价）。
    # 旧实现是 4 级 60cm 宽的台阶（X=390/450/510/570）：60cm 与 150cm 网格不同拍，只有 2 个踏面
    # 落在格心（Z=45/135），Z=90/180 两阶在格子世界里根本不存在，且台阶自身还会把邻格烘死。
    # 现在按格心布置：X=75/225/375/525（每格一个踏面），第 4 阶 Z=180 与高台 Z=200 只差 20cm。
    for index, step_center_x in enumerate([75.0, 225.0, 375.0, 525.0]):
        top_z = 45 * (index + 1)
        spawn_box("Stair_Step_%02d" % index, unreal.Vector(step_center_x, 0, top_z / 2.0), (150, 300, top_z),
                  "01_Elevation_And_Links", material=_mat_wood_deck)

    # 北侧海关仓库外墙（使用标准 400x300 砖墙段避免拉伸，沿 Y=1040 在网格外缘）
    if _mesh_wall_400:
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

    # 海岸礁石、灌木与值班桌椅（均不破坏 NavMesh 连通性）
    spawn_prop("Env_CoastalRock_01", _mesh_rock, unreal.Vector(-1550, -1100, -75), make_rot(yaw=25.0),
               unreal.Vector(2.2, 2.2, 1.8), "00_Terrain_And_Floors", collision="NoCollision")
    spawn_prop("Env_CoastalRock_02", _mesh_rock, unreal.Vector(250, -1250, -80), make_rot(yaw=110.0),
               unreal.Vector(1.8, 2.4, 1.5), "00_Terrain_And_Floors", collision="NoCollision")
    spawn_prop("Env_DockBush_01", _mesh_bush, unreal.Vector(-1120, 810, 0), make_rot(yaw=40.0),
               unreal.Vector(1.1, 1.1, 1.1), "00_Terrain_And_Floors", collision="NoCollision")
    spawn_prop("Env_GuardTable_01", _mesh_table, unreal.Vector(-480, 790, 0), make_rot(yaw=15.0),
               unreal.Vector(1.0, 1.0, 1.0), "00_Terrain_And_Floors", collision="NoCollision", affect_nav=False)
    spawn_prop("Env_GuardChair_01", _mesh_chair, unreal.Vector(-550, 740, 0), make_rot(yaw=50.0),
               unreal.Vector(1.0, 1.0, 1.0), "00_Terrain_And_Floors", collision="NoCollision", affect_nav=False)
    log("港口石板地面、海面、仓库围墙与木质高台完成")


def build_cover():
    # 占格契约：掩体中心必须落在格心、足迹 <= 150cm，一个掩体只占一格。
    # 旧摆法（X=-300 / 150 / -750 等）正好压在格线上，120cm 的箱子把周围 2×2 共 4 格都烘成
    # 不可走（实测 4 格/个），玩家看到的是"箱子旁边一大片走不了的空地"。
    for index, y in enumerate([-525.0, 525.0]):
        mark_no_walk_surface(spawn_box("Cover_Half_%02d" % index, unreal.Vector(-225, y, 50), (120, 120, 100),
                                       "02_Cover_And_Destructibles", material=_mat_wood_oak), "Cover_Half")
    # 四分之三掩体（顶面 155cm）-> 松木叠箱
    mark_no_walk_surface(spawn_box("Cover_ThreeQuarter_00", unreal.Vector(75, -525, 77.5), (120, 120, 155),
                                   "02_Cover_And_Destructibles", material=_mat_wood_pine), "Cover_ThreeQuarter")
    # 全掩体石砖墙（>=220cm）：厚 120cm（<= 一格），长 600cm 恰好 4 格，只占一整列 4 格，
    # 不再像旧版 40cm 薄墙那样跨在格线上、把两侧各一列都判死。
    mark_no_walk_surface(spawn_box("Cover_Full_Wall_00", unreal.Vector(-675, 0, 120), (120, 600, 240),
                                   "02_Cover_And_Destructibles", material=_mat_brick), "Cover_Full_Wall")
    log("掩体分级完成（按格心对齐，1 掩体 = 1 格）")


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
              material=_mat_water, collision="NoCollision", affect_nav=False)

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
    # 可破坏油桶（交互物 + 锈蚀金属圆柱），落在格心，占地 1 格
    barrel = spawn_entity(CLS_INTERACTABLE, "Prop_OilBarrel_01",
                          ground(unreal.Vector(375, -525, 0), 55.0), "02_Cover_And_Destructibles", "Prop_OilBarrel_01")
    barrel.mesh_component.set_static_mesh(_cylinder)
    barrel.mesh_component.set_collision_profile_name("BlockAll")
    if _mat_rust:
        barrel.mesh_component.set_material(0, _mat_rust)
    barrel.set_actor_scale3d(unreal.Vector(0.8, 0.8, 1.1))
    mark_no_walk_surface(barrel, "Prop_OilBarrel")
    barrel.set_editor_property("bIsLocked", False)
    barrel.set_editor_property("ObjectHP", 12)
    barrel.set_editor_property("DisplayName", unreal.Text("生锈的油桶"))

    # 补给箱（可搜刮容器 Cont_Supply_01），格心对齐并避开 Y=-900 地板边缘
    crate = spawn_entity(CLS_INTERACTABLE, "Cont_Supply_01",
                         ground(unreal.Vector(-225, -675, 0), 50.0), "04_Gameplay_Entities", "Cont_Supply_01")
    if _mat_wood_pine:
        crate.mesh_component.set_material(0, _mat_wood_pine)
    crate.set_actor_scale3d(unreal.Vector(1.1, 1.1, 1.0))
    mark_no_walk_surface(crate, "Cont_Supply")
    crate.set_editor_property("bIsLocked", False)
    crate.set_editor_property("LootContainerId", unreal.Name("Cont_Supply_01"))
    crate.set_editor_property("DisplayName", unreal.Text("补给箱"))
    log("可破坏物与容器完成")


def build_doors():
    # 可撬侧门（白色路径：SleightOfHand DC 13）
    side_door = spawn_entity(CLS_DOOR, "Door_Side_01",
                             ground(unreal.Vector(-900, 700, 0), 110.0), "04_Gameplay_Entities", "Door_Side_01")
    if _mat_wood_walnut:
        side_door.mesh_component.set_material(0, _mat_wood_walnut)
    side_door.set_actor_scale3d(unreal.Vector(0.15, 1.2, 2.2))
    side_door.set_editor_property("bIsLocked", True)
    side_door.set_editor_property("bAllowLockpick", True)
    side_door.set_editor_property("LockDC", 13)
    side_door.set_editor_property("UnlockFact", unreal.Name("DockSideDoor_Open"))
    side_door.set_editor_property("DisplayName", unreal.Text("码头侧门"))
    side_door.set_lock_skill_by_name("Skill.SleightOfHand")

    # 侧门两侧石柱装饰（不挡通行、NavMesh 与点击）
    for idx, dy in enumerate((-90, 90)):
        spawn_box("Env_SideDoorPost_%02d" % idx, unreal.Vector(-900, 700 + dy, 120), (35, 35, 240),
                  "04_Gameplay_Entities", material=_mat_brick, collision="NoCollision", affect_nav=False)

    # 主线铁门（防逃课：禁撬，必须钥匙；或由守卫口头放行 DockGate_Passed 直接通行——社交路线）
    gate = spawn_entity(CLS_DOOR, "Gate_Dock_01",
                        ground(unreal.Vector(1000, 800, 0), 130.0), "04_Gameplay_Entities", "Gate_Dock_01")
    if _mat_steel:
        gate.mesh_component.set_material(0, _mat_steel)
    gate.set_actor_scale3d(unreal.Vector(0.2, 2.0, 2.6))
    gate.set_editor_property("bIsLocked", True)
    gate.set_editor_property("bAllowLockpick", False)
    gate.set_editor_property("RequiredKeyId", unreal.Name("Key_DockGate"))
    gate.set_editor_property("UnlockFact", unreal.Name("DockGate_Open"))
    gate.set_editor_property("AdditionalUnlockFacts", [unreal.Name("DockGate_Passed")])
    gate.set_editor_property("DisplayName", unreal.Text("码头铁门"))

    # 铁门门柱
    for idx, dy in enumerate((-135, 135)):
        spawn_box("Env_GatePillar_%02d" % idx, unreal.Vector(1000, 800 + dy, 145), (50, 50, 290),
                  "04_Gameplay_Entities", material=_mat_brick, collision="NoCollision", affect_nav=False)
    log("门禁完成（侧门可撬 / 铁门禁撬 / 放行可通行）")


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

    try:
        sky_component = sky.get_component_by_class(unreal.SkyLightComponent)
        sky_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        sky_component.set_editor_property("real_time_capture", True)
        sky_component.set_intensity(0.65)
        light_component = light.get_component_by_class(unreal.DirectionalLightComponent)
        light_component.set_intensity(4.5)
    except Exception:
        pass

    # 指数高度雾：平滑海天过渡，消除远方地平线硬切边
    fog = actor_subsystem.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    fog.set_actor_label("HeightFog_Harbor")
    fog.set_folder_path("03_Volumes_And_Lighting")
    try:
        fog_comp = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
        fog_comp.set_fog_density(0.008)
        fog_comp.set_fog_inscattering_color(unreal.LinearColor(0.45, 0.58, 0.72, 1.0))
    except Exception:
        pass

    # 码头仓库墙灯与暖色点光源（适度亮度避免石墙过曝，Movable 无需光照烘焙）
    lantern_spots = [(-750, 1005, 220), (-150, 1005, 220), (450, 1005, 220), (960, 670, 240)]
    for idx, (lx, ly, lz) in enumerate(lantern_spots):
        spawn_prop("Env_DockLamp_%02d" % idx, _mesh_lamp, unreal.Vector(lx, ly, lz),
                   make_rot(yaw=-90.0), unreal.Vector(1.0, 1.0, 1.0), "03_Volumes_And_Lighting", collision="NoCollision")
        pt = actor_subsystem.spawn_actor_from_class(unreal.PointLight, unreal.Vector(lx, ly - 35, lz - 15), unreal.Rotator(0, 0, 0))
        pt.set_actor_label("Light_Lantern_%02d" % idx)
        pt.set_folder_path("03_Volumes_And_Lighting")
        try:
            pt_comp = pt.get_component_by_class(unreal.PointLightComponent)
            pt_comp.set_mobility(unreal.ComponentMobility.MOVABLE)
            pt_comp.set_intensity(12.0)
            pt_comp.set_attenuation_radius(500.0)
            pt_comp.set_light_color(unreal.LinearColor(1.0, 0.72, 0.38, 1.0))
        except Exception:
            pass

    log("体积与灯光完成（含 SkyAtmosphere 实时天光 + 海港雾气 + 码头发光灯盏 + 曝光校正）")

    # 无界后处理：把自动曝光压一档，避免石板和墙面过亮
    post = actor_subsystem.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 300), unreal.Rotator(0, 0, 0))
    post.set_actor_label("PostProcess_Exposure")
    post.set_folder_path("03_Volumes_And_Lighting")
    post.set_editor_property("unbound", True)
    try:
        settings = post.get_editor_property("settings")
        settings.set_editor_property("override_auto_exposure_bias", True)
        settings.set_editor_property("auto_exposure_bias", -1.6)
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


def main():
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
    level_subsystem.save_current_level()
    log("烘焙完成：" + LEVEL_PATH)


main()
