# -*- coding: utf-8 -*-
# Remove throwaway probe assets created while validating the animation pipeline.
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "cleanup_probe_assets.txt")
EAL = unreal.EditorAssetLibrary
DIRS = ["/Game/_ProbeAnim", "/Game/_ProbeAnims", "/Game/_ProbeV2", "/Game/_ProbeBS",
        "/Game/_ProbeSeq", "/Game/_ProbeFBXAnim", "/Game/_Probe"]
with open(OUT, "w", encoding="utf-8") as f:
    for d in DIRS:
        ok = True
        if EAL.does_directory_exist(d):
            ok = EAL.delete_directory(d)
        f.write("%s deleted=%s\n" % (d, ok))
    f.write("DONE\n")
os._exit(0)
