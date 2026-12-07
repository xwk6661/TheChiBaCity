# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out10.txt")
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
    add("ops=%d" % cr.get_num_retarget_ops())
    for i in range(cr.get_num_retarget_ops()):
        add("  op %d = %s" % (i, cr.get_op_name(i)))
    try:
        s = cr.get_retarget_chain_settings("Spine")
        add("Spine settings src=%s tgt=%s" % (s.get_editor_property("source_chain"), s.get_editor_property("target_chain")))
    except Exception as e:
        add("get_retarget_chain_settings ERR %r" % e)

    src = EAL.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
    tgt = EAL.load_asset("/Game/_Probe/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard")

    abp = EAL.find_asset_data("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed")
    add("abp class=%s" % abp.asset_class_path.asset_name)
    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget([abp], src, tgt, rtg, "", "", "RT2_", "", True)
    add("ABP retarget -> %d" % len(res))
    for r in res:
        add("   %s class=%s" % (r.package_name, r.asset_class_path.asset_name))
except Exception as e:
    add("ERROR %r" % e)

add("DONE")
unreal.SystemLibrary.quit_editor()
