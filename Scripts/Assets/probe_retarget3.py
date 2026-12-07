# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out9.txt")
if os.path.exists(OUT):
    os.remove(OUT)

def add(s):
    with open(OUT, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")

EAL = unreal.EditorAssetLibrary

try:
    rig_v = EAL.load_asset("/Game/_Probe/IK_Vanguard_Test")
    rig_m = EAL.load_asset("/Game/_Probe/IK_Manny_Test")
    rtg = EAL.load_asset("/Game/_Probe/RTG_MixamoToManny_Test")
    cr = unreal.IKRetargeterController.get_controller(rtg)
    cr.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, rig_v)
    cr.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, rig_m)
    add("rigs set")

    cr.auto_map_chains(unreal.AutoMapChainType.EXACT, True)
    add("auto_map chains=%d" % len(cr.get_all_chain_settings()))

    cfgs = cr.get_all_chain_settings()
    for c in cfgs:
        try:
            add("  map %s -> %s" % (c.get_editor_property("source_chain"), c.get_editor_property("target_chain")))
        except Exception as e:
            add("  map ? %r" % e)
    EAL.save_loaded_asset(rtg)

    src = EAL.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
    tgt = EAL.load_asset("/Game/_Probe/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard")

    seq = EAL.find_asset_data("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle")
    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget([seq], src, tgt, rtg, "", "", "RT2_", "", True)
    add("SEQ retarget -> %d" % len(res))
    for r in res:
        add("   %s class=%s" % (r.package_name, r.asset_class_path.asset_name))
except Exception as e:
    add("ERROR %r" % e)

add("DONE")
unreal.SystemLibrary.quit_editor()
