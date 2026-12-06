# -*- coding: utf-8 -*-
# ============================================================================
# TheChiBaCity - 导入 CausalWorld 环境资产（精选，GLB/glTF/HDR，不含 FBX）。
# 源：E:\llmUsage\DevAsset\Model\CausalWorld_AssetLibrary\Content
# 目标：/Game/Environment/CausalWorld/<Category>/<Name>/StaticMeshes/<Name>
# 说明：GLB 为米制、枢轴在底部中心，直接导入即可（Uniform Scale = 1）。
#       Kenney 的 FBX（Town_Fortifications / Town_Market_Buildings）因 UE 5.6
#       Interchange FBX commandlet 管线卡死，本脚本不导入。
# 运行：UnrealEditor-Cmd.exe <Project>.uproject -run=pythonscript -script=... -unattended -nosplash
# ============================================================================
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "import_causalworld.txt")
if os.path.exists(OUT):
    os.remove(OUT)


def add(s):
    with open(OUT, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")


EAL = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()

SRC_ROOT = r"E:\llmUsage\DevAsset\Model\CausalWorld_AssetLibrary\Content"
DEST_ROOT = "/Game/Environment/CausalWorld"

# (Category, 相对 Content 的源文件)
ASSETS = [
    # ---- 建筑：墙 / 地面 / 楼梯 / 围栏 / 门 / 柱 ----
    ("Architecture", "01_Environment/Abbey_Architecture/SM_Abbey_wall.glb"),
    ("Architecture", "01_Environment/Abbey_Architecture/SM_Abbey_wall_half.glb"),
    ("Architecture", "01_Environment/Abbey_Architecture/SM_Abbey_barrier.glb"),
    ("Architecture", "01_Environment/Abbey_Architecture/SM_Abbey_barrier_half.glb"),
    ("Architecture", "01_Environment/Abbey_Architecture/SM_Abbey_pillar.glb"),
    ("Architecture", "01_Environment/Abbey_Architecture/SM_Abbey_floor_tile_large.glb"),
    ("Architecture", "01_Environment/Abbey_Architecture/SM_Abbey_floor_tile_small_broken_A.glb"),
    ("Architecture", "01_Environment/Abbey_Architecture/SM_Abbey_floor_tile_small_weeds_A.glb"),
    ("Architecture", "01_Environment/Abbey_Architecture/SM_Abbey_floor_wood_large.glb"),
    ("Architecture", "01_Environment/Abbey_Architecture/SM_Abbey_floor_wood_large_dark.glb"),
    ("Architecture", "01_Environment/Abbey_Architecture/SM_Abbey_rubble_large.glb"),
    ("Architecture", "01_Environment/Abbey_Courtyard_Gothic/fence_gate.gltf"),
    ("Architecture", "01_Environment/Abbey_Courtyard_Gothic/lantern_hanging.gltf"),
    ("Architecture", "01_Environment/Abbey_Courtyard_Gothic/lantern_standing.gltf"),
    # ---- 道具：箱 / 桶 / 家具 / 火把 / 旗帜 ----
    ("Props", "02_Props_Interactive/Containers_Loot/SM_Prop_box_large.glb"),
    ("Props", "02_Props_Interactive/Containers_Loot/SM_Prop_box_small.glb"),
    ("Props", "02_Props_Interactive/Containers_Loot/SM_Prop_box_stacked.glb"),
    ("Props", "02_Props_Interactive/Containers_Loot/SM_Prop_crates_stacked.glb"),
    ("Props", "02_Props_Interactive/Containers_Loot/SM_Prop_barrel_small.glb"),
    ("Props", "02_Props_Interactive/Containers_Loot/SM_Prop_barrel_large.glb"),
    ("Props", "02_Props_Interactive/Containers_Loot/SM_Prop_keg.glb"),
    ("Props", "02_Props_Interactive/Containers_Loot/SM_Prop_chest.glb"),
    ("Props", "02_Props_Interactive/Containers_Loot/SM_Prop_chest_gold.glb"),
    ("Props", "02_Props_Interactive/Alchemy_Lighting_Relics/SM_Prop_torch_lit.glb"),
    ("Props", "02_Props_Interactive/Alchemy_Lighting_Relics/SM_Prop_candle_triple.glb"),
    ("Props", "02_Props_Interactive/Alchemy_Lighting_Relics/SM_Prop_bottle_A_labeled_brown.glb"),
    ("Props", "02_Props_Interactive/Alchemy_Lighting_Relics/SM_Prop_bottle_A_labeled_green.glb"),
    ("Props", "02_Props_Interactive/Furniture_Banners/SM_Prop_table_medium.glb"),
    ("Props", "02_Props_Interactive/Furniture_Banners/SM_Prop_chair.glb"),
    ("Props", "02_Props_Interactive/Furniture_Banners/SM_Prop_stool.glb"),
    ("Props", "02_Props_Interactive/Furniture_Banners/SM_Prop_shelf_small.glb"),
    ("Props", "02_Props_Interactive/Furniture_Banners/SM_Prop_banner_patternA_red.glb"),
    ("Props", "02_Props_Interactive/Furniture_Banners/SM_Prop_banner_patternA_blue.glb"),
    # ---- 自然：枯树 ----
    ("Nature", "01_Environment/Abbey_Courtyard_Gothic/tree_dead_medium.gltf"),
    # ---- 灯光：HDRI（先入库，SkyLight 切换可选） ----
    ("Lighting", "03_Lighting_HDRI/HDRI_Abbey_Dusk_Kloppenheim02_1k.hdr"),
]

# 旧的一次性探针目录
if EAL.does_directory_exist("/Game/_CWProbe"):
    EAL.delete_directory("/Game/_CWProbe")
    add("[cleanup] /Game/_CWProbe")

# 幂等：整目录重建（bake 会重新引用，旧关卡在本脚本之后重烘）
if EAL.does_directory_exist(DEST_ROOT):
    if EAL.delete_directory(DEST_ROOT):
        add("[cleanup] removed %s" % DEST_ROOT)
    else:
        add("[cleanup] FAILED to remove %s" % DEST_ROOT)

summary = []
for category, rel in ASSETS:
    src = os.path.join(SRC_ROOT, rel.replace("/", os.sep))
    name = os.path.splitext(os.path.basename(rel))[0]
    if not os.path.isfile(src):
        add("[MISS] %s" % src)
        continue
    dest_path = "%s/%s/%s" % (DEST_ROOT, category, name)
    task = unreal.AssetImportTask()
    task.filename = src
    task.destination_path = dest_path
    task.destination_name = name
    task.automated = True
    task.save = True
    task.replace_existing = True
    at.import_asset_tasks([task])

    found_mesh = None
    found_other = []
    for p in EAL.list_assets(dest_path, recursive=True):
        a = EAL.load_asset(p)
        cls = a.get_class().get_name() if a else "?"
        if cls == "StaticMesh" and found_mesh is None:
            found_mesh = str(p)
        elif cls == "Texture2D":
            found_other.append(str(p))
    if found_mesh:
        mesh = EAL.load_asset(found_mesh)
        b = mesh.get_bounds()
        e = b.box_extent
        add("[OK] %-14s %-32s mesh=%s size=(%.1f, %.1f, %.1f) textures=%d" % (
            category, name, found_mesh, e.x * 2, e.y * 2, e.z * 2, len(found_other)))
        summary.append((category, name, found_mesh))
    else:
        add("[FAIL] %-14s %-32s no StaticMesh under %s" % (category, name, dest_path))

add("---- SUMMARY (%d meshes) ----" % len(summary))
for c, n, m in summary:
    add("%s/%s = %s" % (c, n, m))
add("DONE")
os._exit(0)
