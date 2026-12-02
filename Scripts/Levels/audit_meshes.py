# -*- coding: utf-8 -*-
import unreal
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
les.load_level("/Game/Maps/L_VS_DockyardGate")
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
missing = 0
ok = 0
for a in actors:
    cls = a.get_class().get_name()
    if cls != "StaticMeshActor":
        continue
    comp = a.static_mesh_component
    mesh = comp.get_editor_property("static_mesh")
    loc = a.get_actor_location()
    scale = a.get_actor_scale3d()
    if mesh is None:
        missing += 1
        unreal.log("[MeshAudit] %s 无网格 loc=%s scale=%s" % (a.get_actor_label(), loc, scale))
    else:
        ok += 1
        unreal.log("[MeshAudit] %s mesh=%s loc=(%.0f,%.0f,%.0f) scale=(%.1f,%.1f,%.1f)" % (
            a.get_actor_label(), mesh.get_name(), loc.x, loc.y, loc.z, scale.x, scale.y, scale.z))
unreal.log("[MeshAudit] 有网格 %d，缺网格 %d" % (ok, missing))
