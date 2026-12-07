# -*- coding: utf-8 -*-
"""一次性探针：摸清 CausalWorld 材质 / HDRI / 海水材质的参数面，为风格微调定方案。

输出 Saved/probe_style_mats.txt
"""
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "probe_style_mats.txt")
lines = []


def add(s):
    lines.append(str(s))


def dump_material(mi):
    path = mi.get_path_name()
    cls = mi.get_class().get_name()
    add("--- %s  [%s]" % (path, cls))
    try:
        vec = unreal.MaterialEditingLibrary.get_vector_parameter_names(mi)
        sca = unreal.MaterialEditingLibrary.get_scalar_parameter_names(mi)
        tex = unreal.MaterialEditingLibrary.get_texture_parameter_names(mi)
        add("    vec=[%s] scalar=[%s] tex=[%s]" % (",".join(vec), ",".join(sca), ",".join(tex)))
    except Exception as exc:  # noqa: BLE001
        add("    param err %r" % exc)
    try:
        exprs = unreal.MaterialEditingLibrary.get_material_expressions(mi)
        names = []
        for e in exprs:
            n = e.get_class().get_name()
            if n not in names:
                names.append(n)
        add("    exprs=%s" % ",".join(names[:20]))
        for e in exprs:
            n = e.get_class().get_name()
            if n.endswith("TextureSample") or "TextureSample" in n:
                try:
                    t = e.get_editor_property("texture")
                    add("    texexpr %s -> %s" % (n, t.get_path_name() if t else "None"))
                except Exception:
                    pass
    except Exception as exc:  # noqa: BLE001
        add("    expr err %r" % exc)
    try:
        parent = mi.get_editor_property("parent")
        if parent:
            add("    parent=%s" % parent.get_path_name())
    except Exception:
        pass


add("==== CausalWorld 目录下全部材质/贴图 ====")
assets = unreal.EditorAssetLibrary.list_assets("/Game/Environment/CausalWorld", True, False)
for p in assets:
    if "/StaticMeshes/" in p:
        continue
    a = unreal.EditorAssetLibrary.load_asset(p)
    if a is None:
        continue
    cls = a.get_class().get_name()
    if cls in ("Material", "MaterialInstanceConstant", "MaterialInstance"):
        dump_material(a)
    elif cls.startswith("Texture"):
        add("TEX %s [%s]  w=%s h=%s" % (
            p, cls,
            getattr(a, "blueprint_get_size_x", lambda: "?")(),
            getattr(a, "blueprint_get_size_y", lambda: "?")()))
    else:
        add("ASSET %s [%s]" % (p, cls))

add("")
add("==== HDRI 详情 ====")
hdri = "/Game/Environment/CausalWorld/Lighting/HDRI_Abbey_Dusk_Kloppenheim02_1k/HDRI_Abbey_Dusk_Kloppenheim02_1k"
h = unreal.EditorAssetLibrary.load_asset(hdri)
if h:
    add("class=%s" % h.get_class().get_name())
    for prop in ("srgb", "compression_settings", "lod_group", "never_stream"):
        try:
            add("  %s=%s" % (prop, h.get_editor_property(prop)))
        except Exception:
            pass
    try:
        x, y = h.blueprint_get_size_x(), h.blueprint_get_size_y()
        add("  size=%dx%d  ratio=%.3f" % (x, y, float(x) / max(y, 1)))
    except Exception:
        pass
else:
    add("HDRI 缺失")

add("")
add("==== 参考材质参数 ====")
for p in ("/Game/StarterContent/Materials/M_Water_Ocean.M_Water_Ocean",
          "/Game/StarterContent/Materials/M_Wood_Floor_Walnut_Worn.M_Wood_Floor_Walnut_Worn",
          "/Game/StarterContent/Materials/M_Metal_Rust.M_Metal_Rust"):
    a = unreal.EditorAssetLibrary.load_asset(p)
    if a:
        dump_material(a)
    else:
        add("缺失 %s" % p)

add("")
add("==== 关卡里现有材质槽（装饰件实际使用的材质）====")
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
les.load_level("/Game/Maps/L_VS_DockyardGate")
for act in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    if act.get_class().get_name() != "StaticMeshActor":
        continue
    comp = act.static_mesh_component
    sm = comp.get_editor_property("static_mesh")
    if not sm:
        continue
    for i in range(comp.get_num_materials()):
        m = comp.get_material(i)
        add("LABEL %s | mesh=%s | mat%d=%s" % (
            act.get_actor_label(), sm.get_name(), i, m.get_path_name() if m else "None"))

add("DONE")
with open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
os._exit(0)
