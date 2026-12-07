# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out5.txt")
lines = []

def add(s):
    lines.append(str(s))

def doc(owner, fn):
    f = getattr(owner, fn, None)
    add("DOC %s.%s :: %s" % (getattr(owner, "__name__", owner), fn, (f.__doc__ if f else "MISSING")))

doc(unreal.IKRigDefinitionFactory, "create_new_ik_rig_asset")
doc(unreal.IKRetargetFactory, "create_new_retarget_asset")
doc(unreal.IKRigController, "get_skeletal_mesh")
doc(unreal.IKRetargeterController, "get_all_target_ik_rigs")
doc(unreal.IKRetargeterController, "auto_align_all_bones")
add("IKRetargetFactory public: " + ", ".join(sorted([p for p in dir(unreal.IKRetargetFactory()) if not p.startswith("_")])))

try:
    mesh_v = unreal.EditorAssetLibrary.load_asset("/Game/_Probe/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard")
    mesh_m = unreal.EditorAssetLibrary.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
    add("meshes: v=%s m=%s" % (mesh_v, mesh_m))

    at = unreal.AssetToolsHelpers.get_asset_tools()
    rig_v = at.create_asset("IK_Vanguard", "/Game/_Probe", unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    add("rig_v created: %s" % rig_v)
    cv = unreal.IKRigController.get_controller(rig_v)
    add("rig_v controller: %s" % cv)
    add("rig_v skeletal mesh: %s" % cv.get_skeletal_mesh())
except Exception as e:
    add("STEP1 ERROR %r" % e)

add("DONE")
with open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
