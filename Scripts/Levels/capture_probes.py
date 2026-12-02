# -*- coding: utf-8 -*-
# ============================================================================
# TheChiBaCity - 编辑器侧多机位截图（Run_Visual_Probes.bat 的备选通道）
#
# 为什么需要它：-game 独立视口在本机后台启动时可能拿到全黑帧（窗口未呈现），
# 而编辑器视口截图稳定可用（CausalWorld 同款输出目录 Saved/Screenshots/WindowsEditor）。
#
# 运行：UnrealEditor-Cmd.exe <Project>.uproject -ExecutePythonScript="...\capture_probes.py" -unattended -nosplash
# ============================================================================

import os
import unreal

MAP = "/Game/Maps/L_VS_DockyardGate"
RES_X = 1280
RES_Y = 720

level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

out_dir = os.path.join(unreal.Paths.project_saved_dir(), "Screenshots", "L_VS_DockyardGate")
os.makedirs(out_dir, exist_ok=True)


def log(msg):
    unreal.log("[CaptureProbes] " + msg)


def gather_cameras():
    cameras = []
    for actor in actor_subsystem.get_all_level_actors():
        if actor.get_class().get_name() != "CameraActor":
            continue
        tags = [str(t) for t in actor.get_editor_property("tags")]
        if "ProbeCamera" not in tags:
            continue
        name = next((t for t in tags if t.startswith("Probe_")), actor.get_actor_label())
        cameras.append((name, actor))
    cameras.sort(key=lambda item: item[0])
    return cameras


def main():
    level_subsystem.load_level(MAP)
    cameras = gather_cameras()
    if not cameras:
        raise RuntimeError("未找到 Tag=ProbeCamera 的机位")

    log("载入 %s，机位 %d 个" % (MAP, len(cameras)))

    for name, camera in cameras:
        shot_path = os.path.join(out_dir, name)

        # 首选：直接把机位 Actor 传给自动化截图，无需操纵视口
        try:
            unreal.AutomationLibrary.take_high_res_screenshot(RES_X, RES_Y, shot_path, camera, False, False)
            log("截图 %s" % shot_path)
            continue
        except Exception as exc:  # noqa: BLE001
            log("传入机位截图失败(%s)，回退视口切换" % exc)

        try:
            location = camera.get_actor_location()
            rotation = camera.get_actor_rotation()
            unreal.EditorLevelLibrary.set_level_viewport_camera_info(location, rotation)
            unreal.EditorLevelLibrary.editor_invalidate_viewports()
            unreal.AutomationLibrary.take_high_res_screenshot(RES_X, RES_Y, shot_path, None, False, False)
            log("回退视口截图 %s" % shot_path)
        except Exception as exc:  # noqa: BLE001
            log("截图彻底失败：%s" % exc)

    log("完成：%d 张 -> %s" % (len(cameras), out_dir))


main()
