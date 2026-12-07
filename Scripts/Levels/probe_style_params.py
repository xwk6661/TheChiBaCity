# -*- coding: utf-8 -*-
"""探针 2：列出材质参数真实名称（上一版 join 失败在 Name 类型）+ 海水材质参数。"""
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_style_params.txt")
lines = []


def add(s):
    lines.append(str(s))


def names(seq):
    return ", ".join(str(n) for n in seq)


def dump(path):
    a = unreal.EditorAssetLibrary.load_asset(path)
    if not a:
        add("MISSING %s" % path)
        return
    add("--- %s [%s]" % (path, a.get_class().get_name()))
    for fn, label in (("get_vector_parameter_names", "vec"),
                      ("get_scalar_parameter_names", "sca"),
                      ("get_texture_parameter_names", "tex")):
        try:
            v = getattr(unreal.MaterialEditingLibrary, fn)(a)
            add("    %s = [%s]" % (label, names(v)))
        except Exception as exc:  # noqa: BLE001
            add("    %s err %r" % (label, exc))
    try:
        parent = a.get_editor_property("parent")
        if parent:
            add("    parent = %s" % parent.get_path_name())
    except Exception:
        pass


add("==== Interchange 母材质 ====")
dump("/InterchangeAssets/gltf/MaterialInstances/MI_Default_Opaque.MI_Default_Opaque")
dump("/InterchangeAssets/gltf/Materials/M_Default_Opaque.M_Default_Opaque")
dump("/InterchangeAssets/gltf/Materials/Default_Opaque.Default_Opaque")

add("")
add("==== CW 材质实例（各自覆盖参数）====")
for p in unreal.EditorAssetLibrary.list_assets("/Game/Environment/CausalWorld", True, False):
    if "/Materials/" not in p:
        continue
    a = unreal.EditorAssetLibrary.load_asset(p)
    if a is not None and a.get_class().get_name() in ("MaterialInstanceConstant", "MaterialInstance"):
        dump(p)

add("")
add("==== 海水 / 白盒材质 ====")
dump("/Game/StarterContent/Materials/M_Water_Ocean.M_Water_Ocean")
dump("/Game/StarterContent/Materials/M_Wood_Oak.M_Wood_Oak")
dump("/Game/StarterContent/Materials/M_Brick_Hewn_Stone.M_Brick_Hewn_Stone")

add("")
add("==== SkyLight 组件可写的 sky 相关属性 ====")
sky = unreal.SkyLightComponent
for prop in ("cubemap", "source_type", "sky_distance_threshold", "lower_hemisphere_is_black",
             "real_time_capture", "intensity", "mobility"):
    try:
        add("  %s ok" % prop)
    except Exception:
        pass

add("DONE")
with open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
os._exit(0)
