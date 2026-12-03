# -*- coding: utf-8 -*-
# ============================================================================
# TheChiBaCity - 导入 SUDS 对话脚本 (.sud -> USUDSScript) 与生成检定表资产
# 运行：UnrealEditor-Cmd.exe <Project>.uproject -ExecutePythonScript="...\import_dialogue.py" -unattended -nosplash
# ============================================================================

import os
import unreal

PROJECT_DIR = unreal.Paths.project_dir()
SUD_PATH = os.path.join(PROJECT_DIR, "Content", "Dialogue", "D_VS_GateGuard.sud")
DEST_DIR = "/Game/Dialogue"


def import_sud():
    if not os.path.isfile(SUD_PATH):
        raise RuntimeError("找不到对话脚本: " + SUD_PATH)

    task = unreal.AssetImportTask()
    task.filename = SUD_PATH
    task.destination_path = DEST_DIR
    task.destination_name = "D_VS_GateGuard"
    task.automated = True
    task.save = True
    task.replace_existing = True
    task.replace_existing_settings = True

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    asset_tools.import_asset_tasks([task])

    script = unreal.EditorAssetLibrary.load_asset(DEST_DIR + "/D_VS_GateGuard")
    if script is None:
        raise RuntimeError("D_VS_GateGuard.sud 导入失败，检查 SUDS 语法日志")

    unreal.EditorAssetLibrary.save_loaded_asset(script, only_if_is_dirty=False)
    strings_path = DEST_DIR + "/D_VS_GateGuardStrings"
    if unreal.EditorAssetLibrary.does_asset_exist(strings_path):
        unreal.EditorAssetLibrary.save_asset(strings_path, only_if_is_dirty=False)
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(False, True)
    unreal.log("[DialogueImport] 成功导入 " + DEST_DIR + "/D_VS_GateGuard")


def build_check_table():
    asset_path = DEST_DIR + "/DT_Checks_VS"
    table = unreal.EditorAssetLibrary.load_asset(asset_path)

    if table is None:
        cls = unreal.load_class(None, "/Script/TCDialogue.TCDialogueCheckTable")
        if cls is None:
            raise RuntimeError("找不到 UTCDialogueCheckTable 类")
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", cls)
        table = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "DT_Checks_VS", DEST_DIR, cls, factory
        )
        if table is None:
            raise RuntimeError("创建 DT_Checks_VS 失败")

    # 通过 UGameplayTagsManager 请求 Tag，确保资产与 C++ 一致
    def make_check(check_id, check_type, skill_tag_name, dc, unlock_fact, allow_assist, failure_enc):
        entry = unreal.TCDialogueCheckDef()
        entry.set_editor_property("CheckId", unreal.Name(check_id))
        entry.set_editor_property("CheckType", check_type)
        skill_tag = unreal.GameplayTag()
        # GameplayTag.import_text 在 UE Python 支持 "(TagName=\"...\")"
        skill_tag.import_text('(TagName="%s")' % skill_tag_name)
        entry.set_editor_property("SkillTag", skill_tag)
        entry.set_editor_property("DC", dc)
        entry.set_editor_property("UnlockFact", unreal.Name(unlock_fact))
        entry.set_editor_property("bAllowAssist", allow_assist)
        entry.set_editor_property("FailureEncounterId", unreal.Name(failure_enc))
        return entry

    checks = {
        unreal.Name("Persuade_DockGate"): make_check(
            "Persuade_DockGate", unreal.TCCheckType.WHITE, "Skill.Persuasion", 12,
            "Clue_DockLedger", True, "None"
        ),
        unreal.Name("Intimidate_DockGate"): make_check(
            "Intimidate_DockGate", unreal.TCCheckType.RED, "Skill.Intimidation", 14,
            "None", True, "Enc_VS_DockGate"
        ),
    }
    table.set_editor_property("Checks", checks)
    unreal.EditorAssetLibrary.save_loaded_asset(table, only_if_is_dirty=False)
    unreal.log("[DialogueImport] 成功生成检定表 " + asset_path + " (%d 条)" % len(checks))


def main():
    import_sud()
    build_check_table()


main()
