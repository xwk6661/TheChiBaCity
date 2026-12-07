# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out8.txt")
lines = []
def add(s): lines.append(str(s))

EAL = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()

rig_v = EAL.load_asset("/Game/_Probe/IK_Vanguard_Test")
rig_m = EAL.load_asset("/Game/_Probe/IK_Manny_Test")
rtg = EAL.load_asset("/Game/_Probe/RTG_MixamoToManny_Test")
cr = unreal.IKRetargeterController.get_controller(rtg)
cr.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, rig_v)
cr.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, rig_m)

for force in [True]:
    try:
        cr.auto_map_chains(unreal.AutoMapChainType.EXACT, force)
        add("auto_map force=%s -> chains=%d" % (force, len(cr.get_all_chain_settings())))
    except Exception as e:
        add("auto_map ERR %r" % e)

src = EAL.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
tgt = EAL.load_asset("/Game/_Probe/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard")

# A) AnimBlueprint retarget?
abp = EAL.find_asset_data("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed")
add("abp asset class = %s" % abp.asset_class_path.asset_name)
try:
    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
        [abp], src, tgt, rtg, "", "", "RT2_", "", True)
    add("ABP retarget -> %d" % len(res))
    for r in res:
        add("   %s class=%s" % (r.package_name, r.asset_class_path.asset_name))
except Exception as e:
    add("ABP retarget ERR %r" % e)

# B) AnimSequence retarget
seq = EAL.find_asset_data("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle")
add("seq class = %s" % seq.asset_class_path.asset_name)
try:
    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
        [seq], src, tgt, rtg, "", "", "RT2_", "", True)
    add("SEQ retarget -> %d" % len(res))
    for r in res:
        a = EAL.load_asset(r.package_name)
        add("   %s class=%s skel=%s" % (r.package_name, r.asset_class_path.asset_name,
                                        (a.get_editor_property("skeleton").get_name() if a and hasattr(a, "get_editor_property") else "?")))
except Exception as e:
    add("SEQ retarget ERR %r" % e)

add("DONE")
with open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
