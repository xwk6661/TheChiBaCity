# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out3.txt")
lines = []

def add(s):
    lines.append(str(s))

def props(obj):
    try:
        return ", ".join([p for p in obj.get_editor_property_names()]) if hasattr(obj, "get_editor_property_names") else "?"
    except Exception as e:
        return "ERR %r" % e

for cname in ["FbxImportUI", "FbxSkeletalMeshImportData", "FbxAnimSequenceImportData",
              "InterchangeGenericAssetsPipeline", "InterchangeGenericMeshPipeline",
              "InterchangeGenericAnimationPipeline", "InterchangeSkeletalMeshImportSettings"]:
    cls = getattr(unreal, cname, None)
    if cls is None:
        add("%s MISSING" % cname)
        continue
    try:
        cdo = unreal.get_default_object(cls)
        add("%s PROPS: %s" % (cname, ", ".join(sorted(cdo.get_editor_property_names()))))
    except Exception as e:
        add("%s PROPS ERR %r" % (cname, e))

# All interchange-ish pipeline classes
add("PIPELINES: " + ", ".join(sorted([n for n in dir(unreal) if "Pipeline" in n])))

# one animation FBX size check
a = r"E:\llmUsage\DevAsset\Mixamo\data\animations\04-locomotion\Walking.fbx"
if os.path.isfile(a):
    add("Walking.fbx size = %d KB" % (os.path.getsize(a) // 1024))
else:
    add("Walking.fbx missing; sample:")
    d = r"E:\llmUsage\DevAsset\Mixamo\data\animations\04-locomotion"
    for f in sorted(os.listdir(d))[:5]:
        add("  %s %d KB" % (f, os.path.getsize(os.path.join(d, f)) // 1024))

add("DONE")
with open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
