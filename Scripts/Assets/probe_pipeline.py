# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out13.txt")
if os.path.exists(OUT):
    os.remove(OUT)

def add(s):
    with open(OUT, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")

def pdir(o):
    return sorted([p for p in dir(o) if not p.startswith("_") and not callable(getattr(o, p, None))])

try:
    p = unreal.InterchangeGenericAssetsPipeline()
    add("AssetsPipeline props: " + ", ".join(pdir(p)))
    try:
        csa = p.get_editor_property("common_skeletal_meshes_and_animations_properties")
        add("common_skela props: " + ", ".join(pdir(csa)))
        try:
            sk = csa.get_editor_property("skeleton")
            add("skeleton prop = %s" % sk)
        except Exception as e:
            add("skeleton prop ERR %r" % e)
    except Exception as e:
        add("csa ERR %r" % e)
    for sub in ["mesh_pipeline", "animation_pipeline", "material_pipeline", "texture_pipeline"]:
        try:
            v = p.get_editor_property(sub)
            add("%s -> %s props: %s" % (sub, type(v).__name__, ", ".join(pdir(v))))
        except Exception as e:
            add("%s ERR %r" % (sub, e))
except Exception as e:
    add("PIPE ERR %r" % e)

add("DONE")
os._exit(0)
