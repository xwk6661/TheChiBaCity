# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out11.txt")
if os.path.exists(OUT):
    os.remove(OUT)

def add(s):
    with open(OUT, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")

EAL = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()

try:
    rig_v = EAL.load_asset("/Game/_Probe/IK_Vanguard_Test")
    rig_m = EAL.load_asset("/Game/_Probe/IK_Manny_Test")
    rtg = EAL.load_asset("/Game/_Probe/RTG_MixamoToManny_Test")
    src = EAL.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
    tgt = EAL.load_asset("/Game/_Probe/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard")
    add("loaded")

    abp = EAL.find_asset_data("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed")
    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget([abp], src, tgt, rtg, "", "", "RT3_", "", True)
    add("retarget -> %d" % len(res))
    for r in res:
        a = EAL.load_asset(r.package_name)
        ok = False
        if a:
            try:
                EAL.save_loaded_asset(a)
                ok = True
            except Exception as e:
                add("  save err %r" % e)
        add("  %s class=%s saved=%s" % (r.package_name, r.asset_class_path.asset_name, ok))
    # what about the ABP itself?
    for p in ["/Game/RT3_ABP_Unarmed", "/Game/ABP_Unarmed_RT3"]:
        if EAL.does_asset_exist(p):
            a = EAL.load_asset(p)
            add("ABP FOUND %s class=%s" % (p, a.get_class().get_name()))
    for p in EAL.list_assets("/Game", recursive=False):
        if "RT3" in p:
            add("root asset: %s" % p)
except Exception as e:
    add("ERROR %r" % e)

# --- FBX anim import onto existing skeleton ---
try:
    skel = tgt.get_editor_property("skeleton")
    add("target skeleton = %s" % skel.get_name())
    ui = unreal.FbxImportUI()
    add("FbxImportUI attrs: " + ", ".join([a for a in dir(ui) if not a.startswith("_")]))
    add("has skeletal_mesh_import_data: %s" % hasattr(ui, "skeletal_mesh_import_data"))
    if hasattr(ui, "skeletal_mesh_import_data"):
        smd = ui.get_editor_property("skeletal_mesh_import_data")
        add("SMD attrs: " + ", ".join([a for a in dir(smd) if not a.startswith("_")]))
except Exception as e:
    add("FBX PROBE ERROR %r" % e)

add("DONE")
os._exit(0)
