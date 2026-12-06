# -*- coding: utf-8 -*-
import os
import unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_bounds2.txt")
lines = []
def add(s): lines.append(str(s))
paths = [
 "/Game/Characters/Mixamo/Fighter/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard_By_T__Choonyung",
 "/Game/Characters/Mixamo/Rogue/Akai_E_Espiritu/SkeletalMeshes/Akai_E_Espiritu",
 "/Game/Characters/Mixamo/Cleric/Medea_By_M__Arrebola/SkeletalMeshes/Medea_By_M__Arrebola",
 "/Game/Characters/Mixamo/GuardCaptain/Big_Vegas/SkeletalMeshes/Big_Vegas",
 "/Game/Characters/Mixamo/GuardCrossbow/Ty/SkeletalMeshes/Ty",
 "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple",
]
for p in paths:
    m = unreal.EditorAssetLibrary.load_asset(p)
    if not m:
        add("MISSING %s" % p); continue
    try:
        b = m.get_bounds()
        ext = b.box_extent
        add("%s  half=(%.1f, %.1f, %.1f)  height=%.1f  min_z=%.1f" % (
            p.split("/")[-1], ext.x, ext.y, ext.z, ext.z*2, b.origin.z - ext.z))
    except Exception as e:
        add("%s ERR %r" % (p.split("/")[-1], e))
add("DONE")
with open(OUT, "w", encoding="utf-8") as f: f.write("\n".join(lines))
os._exit(0)
