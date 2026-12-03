# 小队/守卫角色身份巡检（只读，不保存关卡）
# 用途：定位 "-game 实机玩家 Pawn 的 EntityId 为空" 的根因
# 运行：UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript="<本文件>" -unattended -nosplash
#      （禁止加 -nullrhi，否则材质/资产初始化异常，见 docs/04 §3.2）

import unreal

LEVEL_PATH = "/Game/Maps/L_VS_DockyardGate"

level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def log(msg):
    unreal.log("[AuditParty] " + msg)


def describe(actor):
    cls = actor.get_class().get_name()
    label = actor.get_actor_label()

    def prop(name):
        try:
            return actor.get_editor_property(name)
        except Exception as exc:  # 属性不存在或不可读
            return "<%s>" % exc

    entity = prop("EntityId")
    entity_id = "?"
    try:
        entity_id = str(entity.get_editor_property("Id"))
    except Exception:
        entity_id = str(entity)

    controller = actor.get_controller() if hasattr(actor, "get_controller") else None
    log("class=%s label=%s entityId=%s assignedPlayerIndex=%s defaultPlayerIndex=%s controller=%s"
        % (cls, label, entity_id, prop("AssignedPlayerIndex"), prop("DefaultPlayerIndex"),
           controller.get_name() if controller else "None"))


if level_subsystem.load_level(LEVEL_PATH):
    log("已载入 %s" % LEVEL_PATH)
else:
    log("载入关卡失败，按当前已打开关卡巡检")

count = 0
for actor in actor_subsystem.get_all_level_actors():
    if not isinstance(actor, unreal.Actor):
        continue
    cls_name = actor.get_class().get_name()
    if cls_name in ("TCPartyCharacter", "TCNPCCharacter"):
        describe(actor)
        count += 1

log("角色总数 %d" % count)
