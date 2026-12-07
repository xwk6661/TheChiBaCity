# -*- coding: utf-8 -*-
import os
import unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out16.txt")
lines = []
def add(s): lines.append(str(s))
add("fbx classes: " + ", ".join(sorted([n for n in dir(unreal) if "fbx" in n.lower()])[:60]))
try:
    es = unreal.get_default_object(unreal.EditorSettings)
    props = [p for p in dir(es) if not p.startswith("_") and ("interchange" in p.lower() or "fbx" in p.lower())]
    add("EditorSettings flags: " + ", ".join(props))
    for p in props:
        try: add("  %s = %s" % (p, es.get_editor_property(p)))
        except Exception as e: add("  %s ERR %r" % (p, e))
except Exception as e:
    add("ERR %r" % e)
add("DONE")
with open(OUT, "w", encoding="utf-8") as f: f.write("\n".join(lines))
os._exit(0)
