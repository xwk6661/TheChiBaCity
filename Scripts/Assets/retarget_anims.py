# -*- coding: utf-8 -*-
# ============================================================================
# TheChiBaCity - Retarget UE animation set onto Mixamo characters (v2).
# Outputs go to /Game root (engine behavior), then duplicated+consolidated into
# /Game/Characters/Mixamo/<Key>/Anims so references point at final paths.
# Run in EDITOR mode; writes Saved/retarget_anims.txt progressively (DONE marker).
# ============================================================================
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "retarget_anims.txt")
if os.path.exists(OUT):
    os.remove(OUT)

def add(s):
    with open(OUT, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")

EAL = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()

RIGS_ROOT = "/Game/Characters/Mixamo/_Rigs"
MANNY_MESH = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"

CHARS = [
    ("Fighter",       "/Game/Characters/Mixamo/Fighter/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard_By_T__Choonyung"),
    ("Rogue",         "/Game/Characters/Mixamo/Rogue/Akai_E_Espiritu/SkeletalMeshes/Akai_E_Espiritu"),
    ("Cleric",        "/Game/Characters/Mixamo/Cleric/Medea_By_M__Arrebola/SkeletalMeshes/Medea_By_M__Arrebola"),
    ("GuardCaptain",  "/Game/Characters/Mixamo/GuardCaptain/Big_Vegas/SkeletalMeshes/Big_Vegas"),
    ("GuardCrossbow", "/Game/Characters/Mixamo/GuardCrossbow/Ty/SkeletalMeshes/Ty"),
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

# Fallback retarget chains for Mixamo skeletons whose auto template failed.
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

def make_ik_rig(name, mesh_path):
    path = RIGS_ROOT + "/" + name
    if EAL.does_asset_exist(path):
        rig = EAL.load_asset(path)
        return rig, unreal.IKRigController.get_controller(rig)
    rig = at.create_asset(name, RIGS_ROOT, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    c = unreal.IKRigController.get_controller(rig)
    c.set_skeletal_mesh(EAL.load_asset(mesh_path))
    ok = c.apply_auto_generated_retarget_definition()
    if len(c.get_retarget_chains()) == 0:
        added = 0
        for chain_name, sb, eb in FALLBACK_CHAINS:
            try:
                c.add_retarget_chain(chain_name, sb, eb, "")
                added += 1
            except Exception:
                pass
        add("[rig] %s auto=%s fallback_chains=%d" % (name, ok, added))
    EAL.save_loaded_asset(rig)
    return rig, c

def relocate(prefix, anims_dir):
    moved, failed = 0, []
    for p in list(EAL.list_assets("/Game", recursive=False)):
        pn = str(p)
        if pn.startswith("/Game/" + prefix):
            base = pn.rsplit("/", 1)[-1]
            final = anims_dir + "/" + base
            if EAL.duplicate_asset(pn, final) is None:
                failed.append(pn)
                continue
            tgt = EAL.load_asset(final)
            src = EAL.load_asset(pn)
            if not (tgt and src):
                failed.append(pn)
                continue
            if not EAL.consolidate_assets(tgt, [src]):
                failed.append(pn)
                continue
            # consolidate 后引用已指向最终资产，删除 /Game 根的中间副本（否则会留 39 个/角色 的垃圾）
            EAL.delete_asset(pn)
            moved += 1
    return moved, failed

try:
    for p in list(EAL.list_assets("/Game", recursive=False)):
        pn = str(p)
        if any(pn.startswith("/Game/%s_" % k[0]) for k in CHARS):
            EAL.delete_asset(pn)
            add("[cleanup] removed %s" % pn)
    if not EAL.does_directory_exist(RIGS_ROOT):
        EAL.make_directory(RIGS_ROOT)
    rig_m, _ = make_ik_rig("IK_Manny", MANNY_MESH)
    add("[rig] IK_Manny ok")
    mesh_m = EAL.load_asset(MANNY_MESH)

    for key, mesh_path in CHARS:
        anims_dir = "/Game/Characters/Mixamo/%s/Anims" % key
        if not EAL.does_directory_exist(anims_dir):
            EAL.make_directory(anims_dir)

        rig_t, ct = make_ik_rig("IK_" + key, mesh_path)
        add("[rig] IK_%s chains=%d" % (key, len(ct.get_retarget_chains())))

        rtg_path = RIGS_ROOT + "/RTG_" + key
        if EAL.does_asset_exist(rtg_path):
            rtg = EAL.load_asset(rtg_path)
        else:
            rtg = at.create_asset("RTG_" + key, RIGS_ROOT, unreal.IKRetargeter, unreal.IKRetargetFactory())
        cr = unreal.IKRetargeterController.get_controller(rtg)
        cr.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, rig_m)
        cr.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, rig_t)
        cr.add_default_ops()
        cr.auto_map_chains(unreal.AutoMapChainType.EXACT, True)
        try:
            cr.auto_align_all_bones(unreal.RetargetSourceOrTarget.TARGET)
        except Exception as e:
            add("[align] err %r" % e)
        EAL.save_loaded_asset(rtg)

        mesh_t = EAL.load_asset(mesh_path)
        ads = [EAL.find_asset_data(a) for a in ASSETS]
        ads = [a for a in ads if a]
        prefix = key + "_"
        res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(ads, mesh_m, mesh_t, rtg, "", "", prefix, "", True)
        add("[out] %s produced %d" % (key, len(res)))

        moved, failed = relocate(prefix, anims_dir)
        add("[move] %s moved=%d failed=%s" % (key, moved, failed))

        # verify: skeleton of final attack sequence + abp exists
        seq_path = anims_dir + "/" + prefix + "MM_Attack_01"
        abp_path = anims_dir + "/" + prefix + "ABP_Unarmed"
        if EAL.does_asset_exist(seq_path):
            seq = EAL.load_asset(seq_path)
            sk = seq.get_editor_property("skeleton").get_name()
            add("[verify] %s skel=%s len=%.2f" % (seq_path, sk, seq.get_play_length()))
        else:
            add("[verify] MISSING %s" % seq_path)
        add("[verify] ABP %s exists=%s" % (abp_path, EAL.does_asset_exist(abp_path)))

        # save everything in anims_dir
        for p in EAL.list_assets(anims_dir, recursive=True):
            a = EAL.load_asset(p)
            if a:
                EAL.save_loaded_asset(a, only_if_is_dirty=False)
except Exception as e:
    add("ERROR %r" % e)

add("DONE")
