# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out7.txt")
lines = []

def add(s):
    lines.append(str(s))

at = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary

MESH_V_PATH = "/Game/_Probe/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard"
MESH_M_PATH = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"

def make_rig(name, mesh_path):
    mesh = EAL.load_asset(mesh_path)
    rig_path = "/Game/_Probe/" + name
    rig = EAL.load_asset(rig_path) if EAL.does_asset_exist(rig_path) else at.create_asset(name, "/Game/_Probe", unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    c = unreal.IKRigController.get_controller(rig)
    c.set_skeletal_mesh(mesh)
    auto = c.apply_auto_generated_retarget_definition()
    chains = c.get_retarget_chains()
    names = []
    for ch in chains:
        try:
            names.append(str(ch.get_editor_property("chain_name")))
        except Exception:
            names.append("?")
    add("%s auto=%s chains(%d)=%s" % (name, auto, len(chains), names))
    EAL.save_loaded_asset(rig)
    return rig, c

try:
    rig_m, cm = make_rig("IK_Manny_Test", MESH_M_PATH)
    rig_v, cv = make_rig("IK_Vanguard_Test", MESH_V_PATH)

    # if vanguard has no chains, mirror manny's chain names onto mixamo bones
    if len(cv.get_retarget_chains()) == 0:
        add("vanguard custom chains start")
        # manny chain -> mixamo bone guesses
        pairs = [
            ("Root", "Hips", "Hips"),
            ("Spine", "Spine", "Spine2"),
            ("Neck", "Neck", "Head"),
            ("Head", "Head", "HeadTop_End"),
            ("LeftShoulder", "LeftShoulder", "LeftArm"),
            ("LeftArm", "LeftArm", "LeftForeArm"),
            ("LeftForeArm", "LeftForeArm", "LeftHand"),
            ("RightShoulder", "RightShoulder", "RightArm"),
            ("RightArm", "RightArm", "RightForeArm"),
            ("RightForeArm", "RightForeArm", "RightHand"),
            ("LeftUpLeg", "LeftUpLeg", "LeftLeg"),
            ("LeftLeg", "LeftLeg", "LeftFoot"),
            ("LeftFoot", "LeftFoot", "LeftToeBase"),
            ("RightUpLeg", "RightUpLeg", "RightLeg"),
            ("RightLeg", "RightLeg", "RightFoot"),
            ("RightFoot", "RightFoot", "RightToeBase"),
        ]
        for chain_name, s, e in pairs:
            n = cv.add_retarget_chain(chain_name, s, e, "")
            add("  added %s -> %s" % (chain_name, n))
        add("vanguard chains now: %d" % len(cv.get_retarget_chains()))

    rtg_path = "/Game/_Probe/RTG_MixamoToManny_Test"
    rtg = EAL.load_asset(rtg_path) if EAL.does_asset_exist(rtg_path) else at.create_asset("RTG_MixamoToManny_Test", "/Game/_Probe", unreal.IKRetargeter, unreal.IKRetargetFactory())
    cr = unreal.IKRetargeterController.get_controller(rtg)
    cr.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, rig_v)
    cr.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, rig_m)
    cr.add_default_ops()
    cr.auto_map_chains(unreal.AutoMapChainType.EXACT, False)
    add("ops=%d" % cr.get_num_retarget_ops())
    cfgs = cr.get_all_chain_settings()
    add("mapped chains=%d" % len(cfgs))
    for c in cfgs[:8]:
        add("   %s" % c.get_editor_property("target_chain"))
    EAL.save_loaded_asset(rtg)

    # ---- mesh retarget attempt ----
    src_mesh = EAL.load_asset(MESH_V_PATH)
    tgt_mesh = EAL.load_asset(MESH_M_PATH)
    ad = EAL.find_asset_data(MESH_V_PATH)
    add("assetdata=%s class=%s" % (ad, ad.asset_class_path.asset_name if ad else "None"))
    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
        [ad], src_mesh, tgt_mesh, rtg, "", "", "RT_", "", True)
    add("retarget returned %d assets:" % len(res))
    for r in res:
        add("   %s  class=%s" % (r.package_name, r.asset_class_path.asset_name))
except Exception as e:
    add("ERROR %r" % e)

add("DONE")
with open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
