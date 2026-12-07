# -*- coding: utf-8 -*-
import os
import unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_bounds.txt")
lines = []
def add(s): lines.append(str(s))

paths = [
 "/Game/Characters/Mixamo/Fighter/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard_By_T__Choonyung",
 "/Game/Characters/Mixamo/GuardCaptain/Big_Vegas/SkeletalMeshes/Big_Vegas",
 "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple",
]
for p in paths:
    m = unreal.EditorAssetLibrary.load_asset(p)
    if not m:
        add("MISSING %s" % p); continue
    add("== %s" % p.split("/")[-1])
    for name in dir(m):
        if "boun" in name.lower() or "scale" in name.lower():
            add("  attr: %s" % name)
    try:
        b = m.get_editor_property("bounding_box")
        add("  bbox prop: %s" % b)
    except Exception as e:
        add("  bbox prop ERR %r" % e)
add("DONE")
with open(OUT, "w", encoding="utf-8") as f: f.write("\n".join(lines))
os._exit(0)
