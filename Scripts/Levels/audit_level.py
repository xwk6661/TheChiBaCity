# -*- coding: utf-8 -*-
# 关卡内容巡检：统计各层 Actor 数量与 EntityId 有效性（M2 验收辅助）
import unreal

MAP = "/Game/Maps/L_VS_DockyardGate"
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
les.load_level(MAP)

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
counts = {}
missing_id = []

for actor in actors:
    cls_name = actor.get_class().get_name()
    counts[cls_name] = counts.get(cls_name, 0) + 1

    if cls_name in ("ATCInteractableActor", "ATCDoorActor", "ATCPartyCharacter", "ATCNPCCharacter"):
        try:
            entity = actor.get_editor_property("EntityId")
            entity_id = str(entity.get_editor_property("Id"))
        except Exception as exc:  # noqa: BLE001
            entity_id = "<读取失败:%s>" % exc
        if entity_id in ("None", "", "<读取失败>"):
            missing_id.append("%s(%s)" % (actor.get_actor_label(), cls_name))
        else:
            unreal.log("[LevelAudit] %s -> %s" % (actor.get_actor_label(), entity_id))

unreal.log("[LevelAudit] Actor 总数 %d" % len(actors))
for name in sorted(counts):
    unreal.log("[LevelAudit]   %s = %d" % (name, counts[name]))
unreal.log("[LevelAudit] EntityId 缺失 %d 个：%s" % (len(missing_id), ", ".join(missing_id)))
