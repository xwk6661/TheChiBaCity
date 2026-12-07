# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out.txt")
lines = []

def add(s):
    lines.append(str(s))

def names(pred):
    return sorted([n for n in dir(unreal) if pred(n.lower())])

add("retarget: " + ", ".join(names(lambda s: "retarget" in s)))
add("ikrig: " + ", ".join(names(lambda s: "ikrig" in s)))
add("skeleton: " + ", ".join(names(lambda s: "skeleton" in s)))
add("interchange: " + ", ".join(names(lambda s: "interchange" in s)))
add("anim: " + ", ".join(names(lambda s: s.startswith("anim"))))

for cls_name in ["IKRetargetBatchOperation", "IKRetargeter", "IKRigDefinition",
                 "IKRetargeterController", "IKRigController", "SkeletalMeshEditorSubsystem",
                 "AnimationLibrary", "AnimationBlueprintLibrary"]:
    cls = getattr(unreal, cls_name, None)
    if cls is None:
        add("%s = MISSING" % cls_name)
        continue
    add("%s: %s" % (cls_name, ", ".join([m for m in dir(cls) if not m.startswith("_")])))

add("DONE")

with open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
