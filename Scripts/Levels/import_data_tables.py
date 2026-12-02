# -*- coding: utf-8 -*-
# ============================================================================
# TheChiBaCity - DataTable 生成（DT_Skills / DT_Backgrounds）
# 运行：UnrealEditor-Cmd.exe <Project>.uproject -ExecutePythonScript="...\import_data_tables.py" -unattended -nosplash
#
# 为什么不用 AssetImportTask：命令行下 import_asset_tasks 对 CSV 的工厂/行结构装配不可靠，
# 这里改为 create_asset + fill_data_table_from_csv_file，失败会返回明确行数与错误。
# CSV 是唯一权威源（可 diff / 可 review），产物 .uasset 不入仓库。
# ============================================================================

import os
import unreal

PROJECT_DIR = unreal.Paths.project_dir()
DATA_DIR = os.path.join(PROJECT_DIR, "Content", "Data")
DEST_PATH = "/Game/Data"

TABLES = [
    ("DT_Skills.csv", "/Script/TCRPG.TCDTSkillRow", "DT_Skills"),
    ("DT_Backgrounds.csv", "/Script/TCRPG.TCDTBackgroundRow", "DT_Backgrounds"),
]

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()


def build_table(csv_name, struct_path, asset_name):
    csv_path = os.path.join(DATA_DIR, csv_name)
    if not os.path.isfile(csv_path):
        unreal.log_error("[DataTables] 找不到 CSV: " + csv_path)
        return False

    struct = unreal.load_object(None, struct_path)
    if struct is None:
        unreal.log_error("[DataTables] 找不到行结构: " + struct_path)
        return False

    asset_path = DEST_PATH + "/" + asset_name
    table = unreal.EditorAssetLibrary.load_asset(asset_path)

    if table is None:
        factory = unreal.DataTableFactory()
        factory.set_editor_property("struct", struct)
        table = asset_tools.create_asset(asset_name, DEST_PATH, unreal.DataTable, factory)
        if table is None:
            unreal.log_error("[DataTables] 创建资产失败: " + asset_path)
            return False

    if not unreal.DataTableFunctionLibrary.fill_data_table_from_csv_file(table, csv_path):
        unreal.log_error("[DataTables] CSV 填充失败（检查列名与行结构字段是否一致）: " + csv_name)
        return False

    unreal.EditorAssetLibrary.save_loaded_asset(table, only_if_is_dirty=False)

    row_names = unreal.DataTableFunctionLibrary.get_data_table_row_names(table)
    unreal.log("[DataTables] %s -> %s（%d 行）" % (csv_name, asset_path, len(row_names)))
    return len(row_names) > 0


def main():
    ok = True
    for csv_name, struct_path, asset_name in TABLES:
        ok = build_table(csv_name, struct_path, asset_name) and ok

    if not ok:
        raise RuntimeError("DataTable 生成存在失败项")

    unreal.log("[DataTables] 全部完成")


main()
