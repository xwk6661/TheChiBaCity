# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out6.txt")
lines = []

def add(s):
    lines.append(str(s))

for owner in [unreal.IKRigController, unreal.IKRetargeterController]:
    add("%s: %s" % (owner.__name__, ", ".join(sorted([p for p in dir(owner) if "set_" in p or "rig" in p.lower() or "mesh" in p.lower()]))))

try:
    mesh_v = unreal.EditorAssetLibrary.load_asset("/Game/_Probe/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard")
    rig_v = unreal.EditorAssetLibrary.load_asset("/Game/_Probe/IK_Vanguard")
    cv = unreal.IKRigController.get_controller(rig_v)
    cv.set_skeletal_mesh(mesh_v)
    add("set mesh ok -> %s" % cv.get_skeletal_mesh())
    ok = cv.apply_auto_generated_retarget_definition()
    add("auto retarget def = %s" % ok)
    chains = cv.get_retarget_chains()
    add("chains(%d): %s" % (len(chains), [c.get_editor_property("chain_name") for c in chains]))
except Exception as e:
    add("RIG STEP ERROR %r" % e)

try:
    mesh_m = unreal.EditorAssetLibrary.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
    at = unreal.AssetToolsHelpers.get_asset_tools()
    rig_m = at.create_asset("IK_Manny", "/Game/_Probe", unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    cm = unreal.IKRigController.get_controller(rig_m)
    cm.set_skeletal_mesh(mesh_m)
    add("manny auto retarget def = %s" % cm.apply_auto_generated_retarget_definition())
except Exception as e:
    add("MANNY RIG ERROR %r" % e)

try:
    rtg = at.create_asset("RTG_Test", "/Game/_Probe", unreal.IKRetargeter, unreal.IKRetargetFactory())
    add("rtg = %s" % rtg)
    cr = unreal.IKRetargeterController.get_controller(rtg)
    add("rtg methods: " + ", ".join(sorted([p for p in dir(cr) if not p.startswith("_") and ("set" in p or "rig" in p)])))
except Exception as e:
    add("RTG ERROR %r" % e)

add("DONE")
with open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
