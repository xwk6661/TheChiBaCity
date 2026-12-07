# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out4.txt")
lines = []

def add(s):
    lines.append(str(s))

def public(o):
    return sorted([p for p in dir(o) if not p.startswith("_")])

add("IKRigDefinitionFactory: " + ", ".join(public(unreal.IKRigDefinitionFactory())))
add("IKRigDefinition CDO: " + ", ".join(public(unreal.get_default_object(unreal.IKRigDefinition))))
add("IKRetargetFactory: " + ", ".join(public(unreal.IKRetargetFactory())))
add("IKRetargeter CDO: " + ", ".join(public(unreal.get_default_object(unreal.IKRetargeter))))
add("AssetImportTask options doc: " + (unreal.AssetImportTask.options.__doc__ or ""))

add("DONE")
with open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
