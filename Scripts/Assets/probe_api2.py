# -*- coding: utf-8 -*-
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_out2.txt")
lines = []

def add(s):
    lines.append(str(s))

# 1) signatures
for owner, fn in [
    (unreal.IKRetargetBatchOperation, "duplicate_and_retarget"),
    (unreal.IKRigController, "get_controller"),
    (unreal.IKRetargeterController, "get_controller"),
    (unreal.IKRigController, "add_retarget_chain"),
    (unreal.IKRetargeterController, "auto_map_chains"),
    (unreal.IKRetargeterController, "add_default_ops"),
    (unreal.IKRigController, "apply_auto_generated_retarget_definition"),
]:
    f = getattr(owner, fn, None)
    add("DOC %s.%s :: %s" % (owner.__name__, fn, (f.__doc__ if f else "MISSING")))

# 2) glb import test
SRC = r"E:\llmUsage\DevAsset\Mixamo\data\characters\Vanguard_By_T._Choonyung.glb"
add("GLB exists: %s" % os.path.isfile(SRC))
try:
    task = unreal.AssetImportTask()
    task.filename = SRC
    task.destination_path = "/Game/_Probe"
    task.destination_name = "Vanguard"
    task.automated = True
    task.save = True
    task.replace_existing = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    add("import done")
    for p in unreal.EditorAssetLibrary.list_assets("/Game/_Probe", recursive=True, include_folder=False):
        a = unreal.EditorAssetLibrary.load_asset(p)
        add("  ASSET %s class=%s" % (p, a.get_class().get_name() if a else "None"))
except Exception as e:
    add("IMPORT ERROR: %r" % e)

add("DONE")
with open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
