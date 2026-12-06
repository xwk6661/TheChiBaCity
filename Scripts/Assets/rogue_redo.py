# -*- coding: utf-8 -*-
# Rogue redo: import Akai_E_Espiritu as Rogue model, rig, retarget.
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "rogue_redo.txt")
if os.path.exists(OUT):
    os.remove(OUT)

def add(s):
    with open(OUT, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")

EAL = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
RIGS_ROOT = "/Game/Characters/Mixamo/_Rigs"
KEY = "Rogue"
MANNY_MESH = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
SRC = r"E:\llmUsage\DevAsset\Mixamo\data\characters\Akai_E_Espiritu.glb"
DEST_ROOT = "/Game/Characters/Mixamo/Rogue"
ANIMS_DIR = DEST_ROOT + "/Anims"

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
    # 1) wipe previous Rogue model/anims/rigs
    if EAL.does_directory_exist(DEST_ROOT):
        EAL.delete_directory(DEST_ROOT)
        add("[clean] %s" % DEST_ROOT)
    for name in ["IK_" + KEY, "RTG_" + KEY]:
        if EAL.does_asset_exist(RIGS_ROOT + "/" + name):
            EAL.delete_asset(RIGS_ROOT + "/" + name)
            add("[clean] %s" % name)
    for p in list(EAL.list_assets("/Game", recursive=False)):
        pn = str(p)
        if pn.startswith("/Game/" + KEY + "_"):
            EAL.delete_asset(pn)

    # 2) import Akai
    task = unreal.AssetImportTask()
    task.filename = SRC
    task.destination_path = DEST_ROOT
    task.destination_name = "Akai_E_Espiritu"
    task.automated = True
    task.save = True
    task.replace_existing = True
    at.import_asset_tasks([task])
    mesh_path = None
    for p in EAL.list_assets(DEST_ROOT, recursive=True):
        a = EAL.load_asset(p)
        if a and a.get_class().get_name() == "SkeletalMesh":
            mesh_path = str(p)
            break
    add("[import] mesh=%s" % mesh_path)
    if not mesh_path:
        raise RuntimeError("Akai import failed")

    # 3) rigs
    rig_m = EAL.load_asset(RIGS_ROOT + "/IK_Manny")
    rig_t = at.create_asset("IK_" + KEY, RIGS_ROOT, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    ct = unreal.IKRigController.get_controller(rig_t)
    ct.set_skeletal_mesh(EAL.load_asset(mesh_path))
    ok = ct.apply_auto_generated_retarget_definition()
    add("[rig] auto=%s chains=%d" % (ok, len(ct.get_retarget_chains())))
    if len(ct.get_retarget_chains()) == 0:
        raise RuntimeError("auto retarget def failed again")
    EAL.save_loaded_asset(rig_t)

    # 4) retargeter
    rtg = at.create_asset("RTG_" + KEY, RIGS_ROOT, unreal.IKRetargeter, unreal.IKRetargetFactory())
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
    add("[rtg] ready")

    # 5) retarget
    EAL.make_directory(ANIMS_DIR)
    mesh_m = EAL.load_asset(MANNY_MESH)
    mesh_t = EAL.load_asset(mesh_path)
    ads = [EAL.find_asset_data(a) for a in ASSETS]
    ads = [a for a in ads if a]
    prefix = KEY + "_"
    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(ads, mesh_m, mesh_t, rtg, "", "", prefix, "", True)
    add("[out] produced %d" % len(res))

    moved, failed = 0, []
    for p in list(EAL.list_assets("/Game", recursive=False)):
        pn = str(p)
        if pn.startswith("/Game/" + prefix):
            base = pn.rsplit("/", 1)[-1]
            final = ANIMS_DIR + "/" + base
            if EAL.duplicate_asset(pn, final) is not None:
                tgt = EAL.load_asset(final)
                src = EAL.load_asset(pn)
                if tgt and src and EAL.consolidate_assets(tgt, [src]):
                    moved += 1
                    continue
            failed.append(pn)
    add("[move] moved=%d failed=%s" % (moved, failed))
    for p in EAL.list_assets(ANIMS_DIR, recursive=True):
        a = EAL.load_asset(p)
        if a:
            EAL.save_loaded_asset(a, only_if_is_dirty=False)
    add("[verify] ABP exists=%s" % EAL.does_asset_exist(ANIMS_DIR + "/" + prefix + "ABP_Unarmed"))
except Exception as e:
    add("ERROR %r" % e)

add("DONE")
