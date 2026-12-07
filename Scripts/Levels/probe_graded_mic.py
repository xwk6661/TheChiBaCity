# -*- coding: utf-8 -*-
"""探针：对比分级子实例与其父 MIC 的关键参数（排查"分级后出现调色板彩虹"）。"""
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_graded_mic.txt")
lines = []


def add(s):
    lines.append(str(s))


VEC = ("BaseColorFactor", "EmissiveFactor", "BaseColorTexture_OffsetScale",
       "MetallicRoughnessTexture_OffsetScale", "SpecularTexture_OffsetScale")
SCA = ("MetallicFactor", "RoughnessFactor", "EmissiveStrength", "AlphaCutoff",
       "BaseColorTexture_TilingMethod", "BaseColorTexture_Rotation", "BaseColorTexture_TexCoord",
       "SpecularFactor", "IOR", "NormalScale", "OcclusionStrength")

pairs = [
    ("/Game/Environment/CausalWorld/_Graded/MI_SM_Abbey_floor_wood_large_Wood_Graded",
     "/Game/Environment/CausalWorld/Architecture/SM_Abbey_floor_wood_large/SM_Abbey_floor_wood_large/Materials/texture.texture"),
    ("/Game/Environment/CausalWorld/_Graded/MI_SM_Abbey_floor_tile_large_Stone_Graded",
     "/Game/Environment/CausalWorld/Architecture/SM_Abbey_floor_tile_large/SM_Abbey_floor_tile_large/Materials/texture.texture"),
]


def dump(path, tag):
    a = unreal.EditorAssetLibrary.load_asset(path)
    if not a:
        add("%s MISSING %s" % (tag, path))
        return
    add("== %s %s" % (tag, path.split(".")[0]))
    try:
        par = a.get_editor_property("parent")
        add("   parent=%s" % (par.get_path_name() if par else "None"))
    except Exception:
        pass
    for name in VEC:
        try:
            v = unreal.MaterialEditingLibrary.get_material_instance_vector_parameter_value(a, name)
            add("   vec %-38s = (%.3f, %.3f, %.3f, %.3f)" % (name, v.r, v.g, v.b, v.a))
        except Exception as exc:  # noqa: BLE001
            add("   vec %-38s ERR %r" % (name, exc))
    for name in SCA:
        try:
            v = unreal.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(a, name)
            add("   sca %-38s = %.4f" % (name, v))
        except Exception as exc:  # noqa: BLE001
            add("   sca %-38s ERR %r" % (name, exc))
    for name in ("BaseColorTexture", "EmissiveTexture", "MetallicRoughnessTexture"):
        try:
            t = unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(a, name)
            add("   tex %-38s = %s" % (name, t.get_path_name() if t else "None"))
        except Exception as exc:  # noqa: BLE001
            add("   tex %-38s ERR %r" % (name, exc))
    try:
        add("   overrides=%s" % (a.get_editor_property("texture_parameter_values"),))
    except Exception:
        pass


for child, parent in pairs:
    dump(child, "CHILD ")
    dump(parent, "PARENT")

add("DONE")
with open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
os._exit(0)
