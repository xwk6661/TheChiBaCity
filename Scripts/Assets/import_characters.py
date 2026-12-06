# -*- coding: utf-8 -*-
# ============================================================================
# TheChiBaCity - Import 5 Mixamo characters from pre-fixed GLBs.
# 源文件由 Scripts/Assets/prepare_mixamo_glb.py 生成到 Saved/MixamoFixed
# （已烘焙 Armature 缩放/旋转、重算 IBM、蒙皮网格提到场景根、归一化身高）。
# Run: UnrealEditor-Cmd.exe project -run=pythonscript -script=... -unattended -nosplash
# Output report: Saved/import_characters.txt
# ============================================================================
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "import_characters.txt")
if os.path.exists(OUT):
    os.remove(OUT)

def add(s):
    with open(OUT, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")

EAL = unreal.EditorAssetLibrary

CHARS = [
    # (key, fixed glb file)
    ("Fighter",       "Vanguard_By_T._Choonyung.glb"),
    ("Rogue",         "Akai_E_Espiritu.glb"),
    ("Cleric",        "Medea_By_M._Arrebola.glb"),
    ("GuardCaptain",  "Big_Vegas.glb"),
    ("GuardCrossbow", "Ty.glb"),
]
SRC_ROOT = os.path.join(unreal.Paths.project_saved_dir(), "MixamoFixed")
DEST_ROOT = "/Game/Characters/Mixamo"

# ---- wipe previously imported characters / rigs (all regenerated below) ----
if EAL.does_directory_exist(DEST_ROOT):
    if EAL.delete_directory(DEST_ROOT):
        add("[cleanup] removed %s" % DEST_ROOT)
    else:
        add("[cleanup] FAILED to remove %s" % DEST_ROOT)
for stale in ["/Game/_Probe"]:
    if EAL.does_directory_exist(stale):
        EAL.delete_directory(stale)
for p in list(EAL.list_assets("/Game", recursive=False)):
    pn = str(p)
    if any(pn.startswith("/Game/%s_" % k) for k, _ in CHARS) or "RT2_" in pn or "RT3_" in pn:
        if not EAL.delete_asset(pn):
            add("[cleanup] delete failed for %s" % pn)

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
summary = []

for key, fname in CHARS:
    src = os.path.join(SRC_ROOT, fname)
    if not os.path.isfile(src):
        add("[MISS] %s" % src)
        continue
    dest_name = os.path.splitext(fname)[0]
    dest_path = DEST_ROOT + "/" + key
    task = unreal.AssetImportTask()
    task.filename = src
    task.destination_path = dest_path
    task.destination_name = dest_name
    task.automated = True
    task.save = True
    task.replace_existing = True
    asset_tools.import_asset_tasks([task])

    # locate the skeletal mesh that was created
    mesh_asset = None
    found = []
    for p in EAL.list_assets(dest_path, recursive=True):
        a = EAL.load_asset(p)
        if not a:
            continue
        found.append("%s [%s]" % (p, a.get_class().get_name()))
        if a.get_class().get_name() == "SkeletalMesh" and mesh_asset is None:
            mesh_asset = p
    for f in found:
        add("   asset: %s" % f)
    if mesh_asset is None:
        add("[FAIL] %s: no skeletal mesh under %s" % (key, dest_path))
        summary.append((key, None, -1))
        continue
    mesh = EAL.load_asset(mesh_asset)
    skel = mesh.get_editor_property("skeleton")
    try:
        b = mesh.get_bounds()
        ext = b.box_extent
        h = ext.z * 2.0
        foot = b.origin.z - ext.z
    except Exception as e:
        add("[warn] bounds error %r" % e)
        h = -1.0
        foot = -1.0
    try:
        n_mat = len(mesh.get_editor_property("materials"))
    except Exception:
        n_mat = -1
    add("[OK] %s -> mesh=%s skel=%s height=%.1fcm foot_z=%.1f materials=%d" % (
        key, mesh_asset, skel.get_name() if skel else "None", h, foot, n_mat))
    summary.append((key, mesh_asset, h))

add("---- SUMMARY ----")
for k, m, h in summary:
    add("%s = %s height=%.1f" % (k, m, h))
add("DONE")
os._exit(0)
