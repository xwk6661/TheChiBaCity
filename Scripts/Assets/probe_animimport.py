# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out12.txt")
if os.path.exists(OUT):
    os.remove(OUT)

def add(s):
    with open(OUT, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")

EAL = unreal.EditorAssetLibrary

# 1) BlendSpace sample API
bs_cls = unreal.BlendSpace
add("BlendSpace methods: " + ", ".join([m for m in dir(bs_cls) if not m.startswith("_") and ("sample" in m.lower() or "anim" in m.lower())]))

# 2) FBX anim import onto existing skeleton
try:
    tgt = EAL.load_asset("/Game/_Probe/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard")
    skel = tgt.get_editor_property("skeleton")
    add("skeleton=%s class=%s" % (skel.get_name(), skel.get_class().get_name()))

    ui = unreal.FbxImportUI()
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
    ui.set_editor_property("import_animations", True)
    ui.set_editor_property("import_mesh", False)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("skeleton", skel)
    aid = ui.get_editor_property("anim_sequence_import_data")
    aid.set_editor_property("import_uniform_scale", 1.0)
    aid.set_editor_property("import_bone_tracks", True)

    task = unreal.AssetImportTask()
    task.filename = r"E:\llmUsage\DevAsset\Mixamo\data\animations\02-combat\Hook_Punch.fbx"
    task.destination_path = "/Game/_Probe/Anims"
    task.destination_name = "TC_HookPunch"
    task.automated = True
    task.save = True
    task.replace_existing = True
    task.options = ui
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    p = "/Game/_Probe/Anims/TC_HookPunch"
    if EAL.does_asset_exist(p):
        a = EAL.load_asset(p)
        add("imported %s class=%s skel=%s len=%.2f" % (
            p, a.get_class().get_name(),
            a.get_editor_property("skeleton").get_name() if hasattr(a, "get_editor_property") else "?",
            a.get_play_length()))
    else:
        add("IMPORT FAILED - not found at %s" % p)
        add("folder: %s" % EAL.list_assets("/Game/_Probe/Anims", recursive=True))
except Exception as e:
    add("FBX IMPORT ERROR %r" % e)

add("DONE")
os._exit(0)
