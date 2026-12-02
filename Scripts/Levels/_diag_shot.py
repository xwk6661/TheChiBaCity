import os, unreal
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
les.load_level("/Game/Maps/L_VS_DockyardGate")
rot = unreal.Rotator(); rot.pitch = -55.0; rot.yaw = 0.0; rot.roll = 0.0
try:
    unreal.EditorLevelLibrary.set_level_viewport_camera_info(unreal.Vector(-1738, 600, 1081), rot)
    unreal.log("[DiagShot] viewport camera set")
except Exception as exc:
    unreal.log("[DiagShot] camera set failed: %s" % exc)
try:
    unreal.EditorLevelLibrary.editor_invalidate_viewports()
except Exception:
    pass
out = os.path.join(unreal.Paths.project_saved_dir(), "Screenshots", "diag_ui")
unreal.AutomationLibrary.take_high_res_screenshot(1280, 720, out, None, True, False)
unreal.log("[DiagShot] requested " + out)
