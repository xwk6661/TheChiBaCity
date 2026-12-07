# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_mode.txt")
with open(OUT, "w", encoding="utf-8") as f:
    f.write("ran in mode: %s\n" % ("editor" if unreal.is_editor() else "?"))
    f.write("engine version: %s\n" % unreal.SystemLibrary.get_engine_version())
unreal.SystemLibrary.quit_editor()
