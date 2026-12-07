# -*- coding: utf-8 -*-
import os
import unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out15.txt")
with open(OUT, "w", encoding="utf-8") as f:
    im = unreal.InterchangeManager.get_interchange_manager_scripted()
    f.write("scripted: " + ", ".join(sorted([m for m in dir(im) if not m.startswith("_")])) + "\n")
    f.write("DONE\n")
os._exit(0)
