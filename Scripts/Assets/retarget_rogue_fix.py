# -*- coding: utf-8 -*-
# Fix Rogue: rebuild IK rig chains (auto template failed), redo retarget.
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "retarget_rogue_fix.txt")
if os.path.exists(OUT):
    os.remove(OUT)

def add(s):
    with open(OUT, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")

EAL = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
RIGS_ROOT = "/Game/Characters/Mixamo/_Rigs"
KEY = "Rogue"
MESH = "/Game/Characters/Mixamo/Rogue/Ely_By_K_Atienza/SkeletalMeshes/Ely_By_K_Atienza"
MANNY_MESH = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"

FALLBACK_CHAINS = [
    ("Spine", "mixamorig_Spine", "mixamorig_Spine2"),
    ("Neck", "mixamorig_Neck", "mixamorig_Head"),
    ("Head", "mixamorig_Head", "mixamorig_HeadTop_End"),
    ("LeftClavicle", "mixamorig_LeftShoulder", "mixamorig_LeftArm"),
    ("LeftArm", "mixamorig_LeftArm", "mixamorig_LeftForeArm"),
    ("LeftThumb", "mixamorig_LeftHandThumb1", "mixamorig_LeftHandThumb4"),
    ("LeftIndex", "mixamorig_LeftHandIndex1", "mixamorig_LeftHandIndex4"),
    ("LeftMiddle", "mixamorig_LeftHandMiddle1", "mixamorig_LeftHandMiddle4"),
    ("LeftRing", "mixamorig_LeftHandRing1", "mixamorig_LeftHandRing4"),
    ("LeftPinky", "mixamorig_LeftHandPinky1", "mixamorig_LeftHandPinky4"),
    ("RightClavicle", "mixamorig_RightShoulder", "mixamorig_RightArm"),
    ("RightArm", "mixamorig_RightArm", "mixamorig_RightForeArm"),
    ("RightThumb", "mixamorig_RightHandThumb1", "mixamorig_RightHandThumb4"),
    ("RightIndex", "mixamorig_RightHandIndex1", "mixamorig_RightHandIndex4"),
    ("RightMiddle", "mixamorig_RightHandMiddle1", "mixamorig_RightHandMiddle4"),
    ("RightRing", "mixamorig_RightHandRing1", "mixamorig_RightHandRing4"),
    ("RightPinky", "mixamorig_RightHandPinky1", "mixamorig_RightHandPinky4"),
    ("LeftLeg", "mixamorig_LeftUpLeg", "mixamorig_LeftFoot"),
    ("RightLeg", "mixamorig_RightUpLeg", "mixamorig_RightFoot"),
]

ASSETS = [
    "/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed",
    "/Game/Combat/Animations/Crouch/ABP_Crouch",
    "/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01",
    "/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_02",
    "/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_03",
    "/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_ChargedAttack",
    "/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Lgt_01",
    "/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Med_01",
    "/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Hvy_01",
    "/Game/Characters/Mannequins/Anims/Death/MM_Death_Front_01",
    "/Game/Combat/Animations/Crouch/MM_Standing_To_Crouch",
    "/Game/Combat/Animations/Crouch/MM_Crouch_To_Stand",
]

try:
    anims_dir = "/Game/Characters/Mixamo/Rogue/Anims"
    if EAL.does_directory_exist(anims_dir):
        EAL.delete_directory(anims_dir)
        add("[clean] removed %s" % anims_dir)
    for p in list(EAL.list_assets("/Game", recursive=False)):
        pn = str(p)
        if pn.startswith("/Game/Rogue_"):
            EAL.delete_asset(pn)
            add("[clean] removed %s" % pn)

    # rebuild rig from scratch (stale retarget pose breaks auto_map)
    if EAL.does_asset_exist(RIGS_ROOT + "/IK_" + KEY):
        EAL.delete_asset(RIGS_ROOT + "/IK_" + KEY)
        add("[rig] old IK_Rogue deleted")
    rig = at.create_asset("IK_" + KEY, RIGS_ROOT, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    c = unreal.IKRigController.get_controller(rig)
    c.set_skeletal_mesh(EAL.load_asset(MESH))
    if len(c.get_retarget_chains()) == 0:
        added = 0
        for chain_name, sb, eb in FALLBACK_CHAINS:
            try:
                c.add_retarget_chain(chain_name, sb, eb, "")
                added += 1
            except Exception as ex:
                add("[chain] %s err %r" % (chain_name, ex))
        add("[rig] fallback chains added=%d now=%d" % (added, len(c.get_retarget_chains())))
    EAL.save_loaded_asset(rig)
    add("[rig] saved")

    # rebuild retargeter
    rtg_path = RIGS_ROOT + "/RTG_" + KEY
    add("[rtg] exists=%s" % EAL.does_asset_exist(rtg_path))
    if EAL.does_asset_exist(rtg_path):
        EAL.delete_asset(rtg_path)
        add("[rtg] old deleted")
    rtg = at.create_asset("RTG_" + KEY, RIGS_ROOT, unreal.IKRetargeter, unreal.IKRetargetFactory())
    add("[rtg] created=%s" % rtg)
    rig_m = EAL.load_asset(RIGS_ROOT + "/IK_Manny")
    cr = unreal.IKRetargeterController.get_controller(rtg)
    cr.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, rig_m)
    cr.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, rig)
    cr.add_default_ops()
    add("[rtg] ops added")
    cr.auto_map_chains(unreal.AutoMapChainType.EXACT, True)
    try:
        cr.auto_align_all_bones(unreal.RetargetSourceOrTarget.TARGET)
    except Exception as e:
        add("[align] err %r" % e)
    EAL.save_loaded_asset(rtg)
    add("[rtg] rebuilt")

    EAL.make_directory(anims_dir)
    mesh_m = EAL.load_asset(MANNY_MESH)
    mesh_t = EAL.load_asset(MESH)
    ads = [EAL.find_asset_data(a) for a in ASSETS]
    ads = [a for a in ads if a]
    prefix = KEY + "_"
    add("[go] retargeting %d assets" % len(ads))
    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(ads, mesh_m, mesh_t, rtg, "", "", prefix, "", True)
    add("[out] produced %d" % len(res))

    for p in list(EAL.list_assets("/Game", recursive=False)):
        pn = str(p)
        if pn.startswith("/Game/" + prefix):
            base = pn.rsplit("/", 1)[-1]
            final = anims_dir + "/" + base
            if EAL.duplicate_asset(pn, final) is not None:
                tgt = EAL.load_asset(final)
                src = EAL.load_asset(pn)
                if tgt and src and EAL.consolidate_assets(tgt, [src]):
                    continue
            add("[fail] %s" % pn)
    add("[verify] %s exists=%s" % (anims_dir + "/" + prefix + "ABP_Unarmed",
                                   EAL.does_asset_exist(anims_dir + "/" + prefix + "ABP_Unarmed")))
    for p in EAL.list_assets(anims_dir, recursive=True):
        a = EAL.load_asset(p)
        if a:
            EAL.save_loaded_asset(a, only_if_is_dirty=False)
except Exception as e:
    add("ERROR %r" % e)

add("DONE")
