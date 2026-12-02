# -*- coding: utf-8 -*-
import unreal

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
les.load_level("/Game/Maps/L_VS_DockyardGate")
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()

for a in actors:
    cls = a.get_class().get_name()
    if cls == "DirectionalLight":
        comp = a.get_component_by_class(unreal.DirectionalLightComponent)
        unreal.log("[LightAudit] DirectionalLight mobility=%s intensity=%s atmosphereSun=%s" % (
            comp.get_editor_property("mobility"),
            comp.get_editor_property("intensity"),
            comp.get_editor_property("atmosphere_sun_light")))
    elif cls == "SkyLight":
        comp = a.get_component_by_class(unreal.SkyLightComponent)
        unreal.log("[LightAudit] SkyLight mobility=%s intensity=%s realtime=%s lowerBlack=%s" % (
            comp.get_editor_property("mobility"),
            comp.get_editor_property("intensity"),
            comp.get_editor_property("real_time_capture"),
            comp.get_editor_property("lower_hemisphere_is_black")))
    elif cls == "SkyAtmosphere":
        unreal.log("[LightAudit] SkyAtmosphere 存在")
    elif cls == "ExponentialHeightFog":
        unreal.log("[LightAudit] ExponentialHeightFog 存在")
    elif cls == "PostProcessVolume":
        unreal.log("[LightAudit] PostProcessVolume 存在")

# 世界设置：强制无预计算光照
world = unreal.UnrealEditorSubsystem().get_editor_world()
ws = world.get_world_settings()
unreal.log("[LightAudit] ForceNoPrecomputedLighting=%s" % ws.get_editor_property("force_no_precomputed_lighting"))
