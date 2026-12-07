# -*- coding: utf-8 -*-
# Test: does duplicate_and_retarget search/replace rewrite the OUTPUT FOLDER?
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "retarget_test.txt")
if os.path.exists(OUT):
    os.remove(OUT)

def add(s):
    with open(OUT, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")

EAL = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
RIGS_ROOT = "/Game/Characters/Mixamo/_Rigs"

try:
    rig_m = EAL.load_asset(RIGS_ROOT + "/IK_Manny")
    rig_t = EAL.load_asset(RIGS_ROOT + "/IK_Fighter")
    rtg = EAL.load_asset(RIGS_ROOT + "/RTG_Fighter")
    mesh_m = EAL.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
    mesh_t = EAL.load_asset("/Game/Characters/Mixamo/Fighter/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard_By_T__Choonyung")

    ad = EAL.find_asset_data("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle")
    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
        [ad], mesh_m, mesh_t, rtg,
        "/Game/Characters/Mannequins/Anims/Unarmed",
        "/Game/Characters/Mixamo/Fighter/Anims",
        "", "", True)
    add("produced %d" % len(res))
    for r in res:
        add("   %s class=%s" % (r.package_name, r.asset_class_path.asset_name))
    if EAL.does_asset_exist("/Game/TC_MM_Idle"):
        add("root TC_MM_Idle still exists (search/replace did not move)")
except Exception as e:
    add("ERROR %r" % e)

add("DONE")
