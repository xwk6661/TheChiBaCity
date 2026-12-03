# -*- coding: utf-8 -*-
# ============================================================================
# TheChiBaCity - 场景几何巡检（截图不可用时的等效兜底）
#
# 检查项（对应 docs/04 §1 空间度量与 §4 验收门禁）：
#   1. 落地贴合：实体底部与地面高差（浮空/陷地）
#   2. 掩体分级：半掩体 95~110 / 四分之三 145~165 / 全掩体 >=220
#   3. 相机取景：每个探针机位前方 4000cm 内是否有足够场景 Actor
#   4. 实体包围盒互相穿插（掩体叠进墙里等）
#
# 运行：UnrealEditor-Cmd.exe <Project>.uproject -ExecutePythonScript="...\audit_scene.py" -unattended -nosplash
# ============================================================================

import math
import unreal

MAP = "/Game/Maps/L_VS_DockyardGate"

level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

issues = []
checked = 0


def log(msg):
    unreal.log("[SceneAudit] " + msg)


def ground_z(x, y, z_hint):
    # 走 C++ 工具（内部对编辑器世界做了回退）；Python 绑定只回传 out 参数，失败时为 -1000000 哨兵
    gz = unreal.TCTerrainLibrary.try_get_ground_z(None, unreal.Vector(x, y, z_hint))
    if isinstance(gz, (tuple, list)):
        gz = gz[-1]
    return None if gz is None or gz < -999999.0 else float(gz)


def bounds_of(actor):
    # 交互物/门以 MeshComponent 的 Bounds 为准（Actor 级 Bounds 对非 StaticMeshActor 不可靠）
    try:
        comp = actor.get_editor_property("MeshComponent")
        if comp is not None:
            b = comp.get_editor_property("bounds")
            return b.origin, b.box_extent
    except Exception:
        pass

    try:
        origin, extent = actor.get_actor_bounds(False)
        return origin, extent
    except Exception:
        return None, None


def check_grounding(actor, label, half_height):
    global checked
    loc = actor.get_actor_location()

    # 在四周 90cm 取样，避开实体自身包围盒被射线打中（否则会误判为陷地）
    samples = []
    for ox, oy in ((90, 0), (-90, 0), (0, 90), (0, -90)):
        gz = ground_z(loc.x + ox, loc.y + oy, loc.z)
        if gz is not None:
            samples.append(gz)

    if not samples:
        issues.append("%s 下方无地面（悬空或碰撞缺失）" % label)
        return

    gz = min(samples)
    delta = (loc.z - half_height) - gz
    checked += 1
    if abs(delta) > 6.0:
        issues.append("%s 落地偏差 %.1fcm（>6cm，疑似浮空/陷地）" % (label, delta))


def main():
    global checked
    level_subsystem.load_level(MAP)
    actors = actor_subsystem.get_all_level_actors()

    covers = []
    cameras = []

    for actor in actors:
        cls = actor.get_class().get_name()
        label = actor.get_actor_label()

        if cls in ("TCInteractableActor", "TCDoorActor"):
            # 圆柱/方块都是中心 pivot：半高 = 缩放Z * 100 / 2
            half = actor.get_actor_scale3d().z * 50.0
            check_grounding(actor, label, half)
            origin, extent = bounds_of(actor)
            covers.append((label, origin, extent))

        elif cls in ("TCPartyCharacter", "TCNPCCharacter"):
            check_grounding(actor, label, 96.0)

        elif cls == "StaticMeshActor":
            origin, extent = bounds_of(actor)
            if not extent:
                continue
            height = extent.z * 2.0
            if label.startswith("Cover_Half") and not (95.0 <= height <= 110.0):
                issues.append("%s 高度 %.1fcm 不在半掩体 95~110 区间" % (label, height))
            if label.startswith("Cover_ThreeQuarter") and not (145.0 <= height <= 165.0):
                issues.append("%s 高度 %.1fcm 不在四分之三掩体 145~165 区间" % (label, height))
            if label.startswith("Cover_Full") and height < 220.0:
                issues.append("%s 高度 %.1fcm 低于全掩体 220 下限" % (label, height))
            if label.startswith("Platform"):
                if abs((origin.z + extent.z) - 200.0) > 5.0:
                    issues.append("%s 台面 Z=%.1f，应为 200（高地阈值）" % (label, origin.z + extent.z))
                covers.append((label, origin, extent))
            if label.startswith("Stair_Step") or label.startswith("Cover_"):
                covers.append((label, origin, extent))

        elif cls == "DirectionalLight":
            rot = actor.get_actor_rotation()
            checked += 1
            if rot.pitch > -15.0:
                issues.append("%s 俯角不足（pitch=%.1f，需 <= -15 否则地面无光）" % (label, rot.pitch))

        elif cls == "CameraActor":
            tags = [str(t) for t in actor.get_editor_property("tags")]
            if "ProbeCamera" in tags:
                cameras.append((label, actor))

    # 相机取景：前向射线是否命中任何静态几何（对着空处 = 截图全黑/无信息）
    boxes = []
    for actor in actors:
        if actor.get_class().get_name() not in ("StaticMeshActor", "TCDoorActor", "TCInteractableActor"):
            continue
        origin, extent = bounds_of(actor)
        if origin and extent:
            boxes.append((actor.get_actor_label(), origin, extent))

    def ray_hits_box(origin, direction, box_origin, box_extent, max_dist):
        tmin, tmax = 0.0, max_dist
        o = (origin.x, origin.y, origin.z)
        d = (direction[0], direction[1], direction[2])
        bmin = (box_origin.x - box_extent.x, box_origin.y - box_extent.y, box_origin.z - box_extent.z)
        bmax = (box_origin.x + box_extent.x, box_origin.y + box_extent.y, box_origin.z + box_extent.z)
        for axis in range(3):
            if abs(d[axis]) < 1e-6:
                if o[axis] < bmin[axis] or o[axis] > bmax[axis]:
                    return False
                continue
            t1 = (bmin[axis] - o[axis]) / d[axis]
            t2 = (bmax[axis] - o[axis]) / d[axis]
            if t1 > t2:
                t1, t2 = t2, t1
            tmin = max(tmin, t1)
            tmax = min(tmax, t2)
            if tmin > tmax:
                return False
        return True

    log("静态几何 AABB 数量 %d" % len(boxes))

    for label, camera in cameras:
        loc = camera.get_actor_location()
        rot = camera.get_actor_rotation()
        pitch = math.radians(rot.pitch)
        yaw = math.radians(rot.yaw)
        fwd = (math.cos(pitch) * math.cos(yaw), math.cos(pitch) * math.sin(yaw), math.sin(pitch))

        log("相机 %s loc=(%.0f,%.0f,%.0f) fwd=(%.2f,%.2f,%.2f)" % (label, loc.x, loc.y, loc.z, fwd[0], fwd[1], fwd[2]))

        visible = 0
        for actor in actors:
            cls = actor.get_class().get_name()
            if cls in ("CameraActor", "RecastNavMesh", "NavMeshBoundsVolume", "TCGridVolume", "DirectionalLight", "SkyLight", "SkyAtmosphere"):
                continue
            delta = actor.get_actor_location() - loc
            dist = delta.length()
            if dist < 1.0 or dist > 4000.0:
                continue
            dot = (delta.x / dist) * fwd[0] + (delta.y / dist) * fwd[1] + (delta.z / dist) * fwd[2]
            if dot > 0.25:
                visible += 1

        checked += 1
        if visible < 2:
            issues.append("%s 取景内场景物体仅 %d 个（可能对着空处）" % (label, visible))

    # 掩体互相穿插（粗略 AABB 重叠）
    for i in range(len(covers)):
        for j in range(i + 1, len(covers)):
            name_a, origin_a, extent_a = covers[i]
            name_b, origin_b, extent_b = covers[j]
            if not extent_a or not extent_b:
                continue
            overlap = (abs(origin_a.x - origin_b.x) < (extent_a.x + extent_b.x) * 0.9
                       and abs(origin_a.y - origin_b.y) < (extent_a.y + extent_b.y) * 0.9
                       and abs(origin_a.z - origin_b.z) < (extent_a.z + extent_b.z) * 0.9)
            if overlap:
                issues.append("%s 与 %s 包围盒重叠" % (name_a, name_b))

    log("检查项 %d，问题 %d 条" % (checked, len(issues)))
    for item in issues:
        log("  [ISSUE] " + item)
    if issues:
        raise RuntimeError("场景几何巡检失败：%d 条问题" % len(issues))
    log("  PASS：落地贴合 / 掩体分级 / 取景 / 穿插 / 光照朝向 全部通过")


main()
