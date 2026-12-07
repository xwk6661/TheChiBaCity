# -*- coding: utf-8 -*-
# ============================================================================
# Import the merged Mixamo animation GLB (Y Bot carrier + 32 clips) and
# retarget every clip onto the 5 character skeletons.
#
# Run in EDITOR mode (hidden desktop):
#   UnrealEditor.exe <uproject> -ExecutePythonScript="<this>" -nosplash -stdout
# Writes Saved/import_mixamo_anims.txt progressively and os._exit(0) at the end.
# ============================================================================
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "import_mixamo_anims%s.txt" % (
    "_" + os.environ.get("TC_ANIM_CHAR", "").strip() if os.environ.get("TC_ANIM_CHAR", "").strip() else ""))
if os.path.exists(OUT):
    os.remove(OUT)

def add(s):
    with open(OUT, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")
        f.flush()

EAL = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()

SRC_GLB = os.path.join(unreal.Paths.project_saved_dir(), "AnimPipeline", "TC_MixamoAnimMaster.glb")
SRC_ROOT = "/Game/Characters/Mixamo/_Source"
RIGS_ROOT = "/Game/Characters/Mixamo/_Rigs"
MASTER_DIR = SRC_ROOT + "/TC_MixamoAnimMaster/SkeletalMeshes"

CHARS = [
    ("Fighter",       "/Game/Characters/Mixamo/Fighter/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard_By_T__Choonyung"),
    ("Rogue",         "/Game/Characters/Mixamo/Rogue/Akai_E_Espiritu/SkeletalMeshes/Akai_E_Espiritu"),
    ("Cleric",        "/Game/Characters/Mixamo/Cleric/Medea_By_M__Arrebola/SkeletalMeshes/Medea_By_M__Arrebola"),
    ("GuardCaptain",  "/Game/Characters/Mixamo/GuardCaptain/Big_Vegas/SkeletalMeshes/Big_Vegas"),
    ("GuardCrossbow", "/Game/Characters/Mixamo/GuardCrossbow/Ty/SkeletalMeshes/Ty"),
]

# Optional single-character run (TC_ANIM_CHAR=Fighter) keeps each editor boot short.
_only = os.environ.get("TC_ANIM_CHAR", "").strip()
if _only:
    CHARS = [c for c in CHARS if c[0] == _only]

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
        c = unreal.IKRigController.get_controller(rig)
    else:
        rig = at.create_asset(name, RIGS_ROOT, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
        c = unreal.IKRigController.get_controller(rig)
    # Always rebind: a cached rig may point at a previously imported carrier mesh
    # with a different skeleton, which makes the retarget processor assert.
    c.set_skeletal_mesh(EAL.load_asset(mesh_path))
    ok = c.apply_auto_generated_retarget_definition()
    if len(c.get_retarget_chains()) == 0:
        for chain_name, sb, eb in FALLBACK_CHAINS:
            try:
                c.add_retarget_chain(chain_name, sb, eb, "")
            except Exception:
                pass
    EAL.save_loaded_asset(rig)
    add("[rig] %s auto=%s chains=%d" % (name, ok, len(c.get_retarget_chains())))
    return rig, c

def relocate(prefix, dest_dir):
    moved, failed = 0, []
    candidates = []
    for p in EAL.list_assets("/Game", recursive=True):
        pn = str(p)
        base = pn.rsplit("/", 1)[-1]
        if base.startswith(prefix) and not pn.startswith(dest_dir + "/"):
            candidates.append(pn)
    for pn in candidates:
        base = pn.rsplit("/", 1)[-1]
        final = dest_dir + "/" + base
        if EAL.rename_asset(pn, final):
            moved += 1
            continue
        # fallback: duplicate + consolidate + delete
        if EAL.duplicate_asset(pn, final) is None:
            failed.append(pn)
            continue
        tgt = EAL.load_asset(final)
        src = EAL.load_asset(pn)
        if tgt and src and EAL.consolidate_assets(tgt, [src]):
            EAL.delete_asset(pn)
            moved += 1
        else:
            failed.append(pn)
    return moved, failed

try:
    # ---- cleanup previous generated assets ----
    if EAL.does_directory_exist(SRC_ROOT):
        EAL.delete_directory(SRC_ROOT)
        add("[cleanup] %s" % SRC_ROOT)
    for key, _ in CHARS:
        for p in EAL.list_assets("/Game/Characters/Mixamo/%s/Anims" % key, recursive=False):
            base = str(p).rsplit("/", 1)[-1]
            if base.startswith(key + "_TC_") or base.startswith(key + "_TC_TC_"):
                EAL.delete_asset(p)
        for stale in EAL.list_assets("/Game", recursive=False):
            base = str(stale).rsplit("/", 1)[-1]
            if base.startswith(key + "_TC_") or base.startswith(key + "_TC_TC_"):
                EAL.delete_asset(stale)

    # ---- import merged GLB ----
    if not os.path.isfile(SRC_GLB):
        add("[FAIL] missing %s" % SRC_GLB)
        add("DONE")
        os._exit(0)
    task = unreal.AssetImportTask()
    task.filename = SRC_GLB
    task.destination_path = SRC_ROOT
    task.destination_name = "TC_MixamoAnimMaster"
    task.automated = True
    task.save = True
    task.replace_existing = True
    add("[import] %s" % SRC_GLB)
    at.import_asset_tasks([task])

    source_mesh_path = None
    source_anims = []
    for p in EAL.list_assets(SRC_ROOT, recursive=True):
        a = EAL.load_asset(p)
        if not a:
            continue
        cls = a.get_class().get_name()
        if cls == "SkeletalMesh" and source_mesh_path is None:
            source_mesh_path = str(p)
        elif cls == "AnimSequence":
            source_anims.append(str(p))
    add("[import] mesh=%s anims=%d" % (source_mesh_path, len(source_anims)))
    if not source_mesh_path or not source_anims:
        add("[FAIL] import incomplete")
        add("DONE")
        os._exit(0)

    source_mesh = EAL.load_asset(source_mesh_path)
    if EAL.does_asset_exist(RIGS_ROOT + "/IK_MixamoSource"):
        EAL.delete_asset(RIGS_ROOT + "/IK_MixamoSource")
    rig_m, _ = make_ik_rig("IK_MixamoSource", source_mesh_path)

    for key, mesh_path in CHARS:
        anims_dir = "/Game/Characters/Mixamo/%s/Anims" % key
        if not EAL.does_directory_exist(anims_dir):
            EAL.make_directory(anims_dir)
        rig_t, ct = make_ik_rig("IK_" + key, mesh_path)

        rtg_path = RIGS_ROOT + "/RTG_TC_" + key
        if EAL.does_asset_exist(rtg_path):
            EAL.delete_asset(rtg_path)
        rtg = at.create_asset("RTG_TC_" + key, RIGS_ROOT, unreal.IKRetargeter, unreal.IKRetargetFactory())
        cr = unreal.IKRetargeterController.get_controller(rtg)
        cr.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, rig_m)
        cr.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, rig_t)
        cr.add_default_ops()
        cr.auto_map_chains(unreal.AutoMapChainType.EXACT, True)
        try:
            cr.auto_align_all_bones(unreal.RetargetSourceOrTarget.TARGET)
        except Exception as e:
            add("[align] %s err %r" % (key, e))
        EAL.save_loaded_asset(rtg)

        ads = [EAL.find_asset_data(a) for a in source_anims]
        ads = [a for a in ads if a]
        # Source clips are already named TC_<Slot>; prefix only with the character key.
        prefix = key + "_"
        try:
            res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
                ads, source_mesh, EAL.load_asset(mesh_path), rtg, "", "", prefix, "", True)
            add("[retarget] %s produced=%d" % (key, len(res)))
        except Exception as e:
            # The batch auto-saves and its ControlRig validation throws after the
            # assets are written; the files are usable, keep going and clean them up.
            add("[retarget-warn] %s %r" % (key, str(e)[:300]))
        moved, failed = relocate(prefix, anims_dir)
        add("[relocate] %s moved=%d failed=%s" % (key, moved, failed[:5]))

        # verify a few clips + skeleton + hips height
        for slot in ("TC_Idle", "TC_Melee1", "TC_DeathF"):
            p = anims_dir + "/" + prefix + slot
            if EAL.does_asset_exist(p):
                s = EAL.load_asset(p)
                add("[verify] %s len=%.2f skel=%s" % (
                    p, s.get_play_length(), s.get_skeleton().get_name()))
                try:
                    xf = unreal.AnimationLibrary.get_bone_pose_for_time(
                        s, "mixamorig_Hips", min(0.1, s.get_play_length() * 0.5), False)
                    add("[pose] %s hips=%s" % (slot, xf.translation))
                except Exception as e:
                    add("[pose] %s ERR %r" % (slot, e))
            else:
                add("[verify] MISSING %s" % p)

        # Clear the retarget-source mesh reference (it points at the target mesh and
        # makes the asset fail save-time ControlRig validation), then save one by one.
        saved = 0
        for p in EAL.list_assets(anims_dir, recursive=True):
            if not str(p).rsplit("/", 1)[-1].startswith(prefix):
                continue
            a = EAL.load_asset(p)
            if not a:
                continue
            try:
                a.clear_retarget_source_asset()
            except Exception:
                pass
            try:
                EAL.save_loaded_asset(a, only_if_is_dirty=False)
                saved += 1
            except Exception as e:
                add("[save-skip] %s %r" % (p, e))
        add("[save] %s saved=%d" % (key, saved))
except Exception as e:
    add("ERROR %r" % e)

add("DONE")
os._exit(0)
