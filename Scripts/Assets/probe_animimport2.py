# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out14.txt")
if os.path.exists(OUT):
    os.remove(OUT)

def add(s):
    with open(OUT, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")

EAL = unreal.EditorAssetLibrary

try:
    tgt = EAL.load_asset("/Game/_Probe/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard")
    skel = tgt.get_editor_property("skeleton")
    add("skeleton=%s" % skel.get_name())

    pipeline = unreal.InterchangeGenericAssetsPipeline()
    csa = pipeline.get_editor_property("common_skeletal_meshes_and_animations_properties")
    csa.set_editor_property("skeleton", skel)
    csa.set_editor_property("import_only_animations", True)
    csa.set_editor_property("import_meshes_in_bone_hierarchy", True)
    ap = pipeline.get_editor_property("animation_pipeline")
    ap.set_editor_property("import_animations", True)
    ap.set_editor_property("import_bone_tracks", True)

    task = unreal.AssetImportTask()
    task.filename = r"E:\llmUsage\DevAsset\Mixamo\data\animations\02-combat\Hook_Punch.fbx"
    task.destination_path = "/Game/_Probe/Anims"
    task.destination_name = "TC_HookPunch"
    task.automated = True
    task.save = True
    task.replace_existing = True
    task.options = pipeline
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    add("import call done")

    found = EAL.list_assets("/Game/_Probe/Anims", recursive=True)
    add("folder: %s" % found)
    for pth in found:
        a = EAL.load_asset(pth)
        if a and a.get_class().get_name() == "AnimSequence":
            add("OK %s skel=%s len=%.2f" % (pth, a.get_editor_property("skeleton").get_name(), a.get_play_length()))
except Exception as e:
    add("ERROR %r" % e)

add("DONE")
os._exit(0)
