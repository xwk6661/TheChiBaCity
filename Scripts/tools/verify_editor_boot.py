# -*- coding: utf-8 -*-
"""编辑器开机自检：确认模块能加载、关卡能打开、关键资产不缺失，然后干净退出。

用法（隐藏桌面，带超时收尸）：
  python Scripts/tools/run_hidden.py --timeout=180 '"...UnrealEditor-Cmd.exe" "<proj>" \
      -ExecutePythonScript="Scripts/tools/verify_editor_boot.py" -nosplash -stdout -abslog="Saved/verify_boot.log"'

输出 Saved/verify_editor_boot.txt（一行一个结论），日志里搜 [BootCheck] 亦可见。
"""
import os

import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "verify_editor_boot.txt")
lines = []


def add(msg):
    lines.append(msg)
    unreal.log("[BootCheck] " + msg)


def check_asset(path, label):
    exists = unreal.EditorAssetLibrary.does_asset_exist(path)
    add("%-6s %s %s" % ("OK" if exists else "MISS", label, path))
    return exists


# 1. 模块是否加载（能跑到这里，说明 Python 插件与全部 C++ 模块都起来了）
mods = [m.get_name() for m in unreal.ModuleManager.get().get_all_loaded_modules()] if hasattr(unreal, "ModuleManager") else []
add("模块已加载 %d 个（Python 插件可用即视为 C++ 模块加载成功）" % len(mods))

# 2. 关键资产
critical = [
    ("/Game/Maps/L_VS_DockyardGate.L_VS_DockyardGate", "关卡"),
    ("/Game/Characters/Mixamo/Fighter/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard_By_T__Choonyung", "战士网格"),
    ("/Game/Characters/Mixamo/Rogue/Akai_E_Espiritu/SkeletalMeshes/Akai_E_Espiritu", "游荡者网格"),
    ("/Game/Characters/Mixamo/_Rigs/RTG_Fighter.RTG_Fighter", "重定向器"),
    ("/Game/Characters/Mixamo/Fighter/Anims/Fighter_ABP_Unarmed.Fighter_ABP_Unarmed", "战士动画蓝图"),
    ("/Game/Environment/CausalWorld/_Graded/MI_Env_Ocean_Dusk.MI_Env_Ocean_Dusk", "海面分级材质"),
    ("/Game/Environment/CausalWorld/Lighting/HDRI_Abbey_Dusk_Kloppenheim02_1k/HDRI_Abbey_Dusk_Kloppenheim02_1k", "黄昏 HDRI"),
]
missing = sum(0 if check_asset(p, lab) else 1 for p, lab in critical)

# 3. 关卡能否打开 + 角色数量
try:
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    ok = les.load_level("/Game/Maps/L_VS_DockyardGate")
    add("%-6s 打开关卡 load_level -> %s" % ("OK" if ok else "FAIL", ok))
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    pawns = [a for a in actors if a.get_class().get_name() in ("TCCharacterBase", "TCNPCCharacter", "TCPartyCharacter", "BP_Character")]
    add("关卡 Actor %d 个（含角色/单位 %d 个）" % (len(actors), len(pawns)))
except Exception as exc:  # noqa: BLE001
    add("FAIL   打开关卡异常 %r" % exc)
    missing += 1

add("RESULT %s" % ("PASS" if missing == 0 else "FAIL(%d)" % missing))
with open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines) + "\n")
os._exit(0)
