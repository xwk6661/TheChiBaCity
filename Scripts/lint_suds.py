# -*- coding: utf-8 -*-
# ============================================================================
# TheChiBaCity - SUDS 对话脚本 Lint（纯 Python 3，无 UE 依赖，毫秒级）
#
# 检查 Content/Dialogue/*.sud 的结构与项目约定，把"只有跑进游戏、走到那条分支才会暴露"
# 的剧本错误提前到提交前。SUDS 导入器只管语法，不管下面这些语义：
#
#   E（错误，退出码 1）
#     E01 文件不是 UTF-8 / 读不出来
#     E02 标签重复定义
#     E03 goto / gosub 的目标标签不存在
#     E04 [else] / [endif] 没有配对的 [if]、一个 [if] 出现多个 [else]，或文件结束时仍有未闭合的 [if]
#     E05 表达式里的变量没有花括号（SUDSExpression 要求 {Var}）
#     E06 事件参数个数 / 类型不对，或 TC_* 事件不是项目桥接层处理的那几个
#     E07 CheckId / TC_UnlockCheck 指向的检定不在检定表里（import_dialogue.py 与 C++ 兜底表都查）
#     E08 带 CheckId 的选项没有同时写成功 / 失败两个分支
#     E09 [if {LastCheckSuccess}] 写在了检定选项之外
#     E10 #% 用户元数据没有紧贴台词 / 选项行（项目铁律：写在目标行上方）
#     E11 选项行上方没有台词
#   W（警告，--strict 下也算失败）
#     W01 事件里的事实 / 遭遇 Id 在 Source、Scripts、Config 里找不到同名 literal（疑似拼错）
#     W02 goto 目标大小写与标签定义不一致
#     W03 标签定义了但从未被跳转
#     W04 #% 元数据键不是 C++ 实际读取的那几个
#     W05 无法归类的行（既不是台词 / 选项 / 命令 / 标签，也不是台词续行）
#     W06 非 TC_ 前缀的事件（项目桥接层不会处理）
#     W07 不在已知列表里的命令
#
# 用法：
#   python Scripts\lint_suds.py                 # 默认检查 Content/Dialogue/*.sud
#   python Scripts\lint_suds.py --strict        # 警告也算失败
#   python Scripts\lint_suds.py --json          # 机器可读输出
#   python Scripts\lint_suds.py A.sud B.sud     # 只检查指定文件
# ============================================================================

import argparse
import json
import os
import re
import sys

PROJECT_DIR = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
DIALOGUE_DIR = os.path.join(PROJECT_DIR, "Content", "Dialogue")

# 项目桥接层（UTCDialogueManagerSubsystem::HandleDialogueEvent）实际处理的事件：事件名 → 参数个数（含事件名）
KNOWN_EVENTS = {
    "TC_SetFact": 2,
    "TC_UnlockCheck": 1,
    "TC_TriggerEncounter": 1,
    # 对话内扒窃：参数 = 目标 EntityId（复用角色扒窃规则：巧手 vs 被动察觉）
    "TC_Pickpocket": 1,
}

# C++ 实际读取的 #% 用户元数据键
KNOWN_META_KEYS = {"IsPassive", "Skill", "PassiveDC", "VoiceColor", "CheckId"}

KNOWN_COMMANDS = {"if", "else", "endif", "goto", "gosub", "return", "event", "set"}

EXPRESSION_KEYWORDS = {
    "not", "and", "or", "true", "false", "random", "ne", "eq", "gt", "lt", "gte", "lte",
}

INSIGNIFICANT = ("blank", "comment")

LABEL_RE = re.compile(r"^:([A-Za-z_]\w*)$")
CMD_RE = re.compile(r"^\[([A-Za-z_]+)\s*(.*?)\]$", re.S)
CHOICE_RE = re.compile(r"^\*(?:\s+(.*))?$")
META_RE = re.compile(r"^#%\s*([A-Za-z_]\w*)\s*=\s*(.*?)\s*$")
SPEAKER_RE = re.compile(r"^([A-Za-z_]\w*)\s*:\s?(.*)$", re.S)
IDENT_RE = re.compile(r"[A-Za-z_]\w*")

KIND_NAMES = {"cmd": u"命令", "label": u"标签", "other": u"其他"}


class Line(object):
    __slots__ = ("no", "text", "indent", "kind", "cmd", "args", "meta_key", "meta_value", "speaker")

    def __init__(self, no, raw):
        self.no = no
        self.text = raw.strip()
        self.indent = len(raw) - len(raw.lstrip(" \t"))
        self.kind = "other"
        self.cmd = None
        self.args = ""
        self.meta_key = None
        self.meta_value = None
        self.speaker = None


def classify(raw, no):
    line = Line(no, raw)
    text = line.text
    if not text:
        line.kind = "blank"
        return line
    if text.startswith("#%"):
        line.kind = "meta"
        match = META_RE.match(text)
        if match:
            line.meta_key = match.group(1)
            line.meta_value = match.group(2).strip()
        return line
    if text.startswith("#"):
        # 普通注释 / 翻译者注释(#~) / 导入设置(#=)：不参与结构分析
        line.kind = "comment"
        return line
    match = LABEL_RE.match(text)
    if match:
        line.kind = "label"
        line.cmd = match.group(1)
        return line
    match = SPEAKER_RE.match(text)
    if match:
        line.kind = "speaker"
        line.speaker = match.group(1)
        return line
    match = CMD_RE.match(text)
    if match:
        line.kind = "cmd"
        line.cmd = match.group(1).lower()
        line.args = match.group(2).strip()
        return line
    if CHOICE_RE.match(text):
        line.kind = "choice"
        match = CHOICE_RE.match(text)
        line.args = match.group(1) or ""
        return line
    line.kind = "other"
    return line


def split_event_args(arg_text):
    """[event TC_SetFact `DockGate_Passed`, 1] -> ["TC_SetFact", "`DockGate_Passed`", "1"]（事件名后是空格，参数间才是逗号）"""
    if not arg_text:
        return []
    parts = arg_text.split(None, 1)
    name = parts[0]
    rest = parts[1].strip() if len(parts) > 1 else ""
    return [name] + ([piece.strip() for piece in rest.split(",")] if rest else [])


def strip_backticks(token):
    match = re.match(r"^`(.*)`$", token)
    return match.group(1) if match else token


def unbraced_identifiers(expression):
    """去掉 {Var} 之后表达式里残留的裸标识符（关键字除外）"""
    residue = re.sub(r"\{[^{}]*\}", " ", expression)
    return [name for name in IDENT_RE.findall(residue) if name.lower() not in EXPRESSION_KEYWORDS]


def previous_significant(lines, index):
    for candidate in range(index - 1, -1, -1):
        if lines[candidate].kind not in INSIGNIFICANT and lines[candidate].kind != "meta":
            return lines[candidate]
    return None


def choice_body(lines, index):
    """选项体：选项行之后、缩进更深的连续行（到同级或更浅的下一行为止）"""
    choice_indent = lines[index].indent
    body = []
    for candidate in range(index + 1, len(lines)):
        line = lines[candidate]
        if line.kind in INSIGNIFICANT or line.kind == "meta":
            continue
        if line.indent <= choice_indent:
            break
        body.append(line)
    return body


class ProjectContext(object):
    """检定表与代码字面量索引：判断 CheckId / Fact / Encounter 是否真实存在"""

    def __init__(self):
        self._literal_files = None
        self._check_ids = None

    def _iter_project_files(self):
        for root_dir, exts in (
            (os.path.join(PROJECT_DIR, "Source"), (".cpp", ".h")),
            (os.path.join(PROJECT_DIR, "Scripts"), (".py",)),
            (os.path.join(PROJECT_DIR, "Config"), (".ini",)),
        ):
            for dirpath, dirnames, filenames in os.walk(root_dir):
                dirnames[:] = [d for d in dirnames if d not in ("Intermediate", "Binaries", "__pycache__")]
                for filename in filenames:
                    if filename.endswith(exts):
                        yield os.path.join(dirpath, filename)

    def _load_literals(self):
        if self._literal_files is None:
            self._literal_files = []
            for path in self._iter_project_files():
                try:
                    with open(path, "r", encoding="utf-8", errors="ignore") as handle:
                        self._literal_files.append(handle.read())
                except OSError:
                    continue
        return self._literal_files

    def has_literal(self, name):
        return any(name in content for content in self._load_literals())

    def known_check_ids(self):
        if self._check_ids is None:
            found = set()
            sources = (
                os.path.join(PROJECT_DIR, "Source", "TCDialogue", "Private", "TCDialogueManagerSubsystem.cpp"),
                os.path.join(PROJECT_DIR, "Scripts", "Levels", "import_dialogue.py"),
            )
            patterns = (
                re.compile(r'\.CheckId\s*=\s*FName\(TEXT\("([^"]+)"\)\)'),   # C++ 兜底检定表
                re.compile(r'unreal\.Name\(\s*"([^"]+)"\s*\)\s*:'),           # import_dialogue.py 的 checks 字典
            )
            for path in sources:
                if not os.path.isfile(path):
                    continue
                with open(path, "r", encoding="utf-8", errors="ignore") as handle:
                    content = handle.read()
                for pattern in patterns:
                    found.update(pattern.findall(content))
            self._check_ids = found
        return self._check_ids


class LintReport(object):
    def __init__(self, path):
        self.path = path
        self.issues = []
        self.stats = {"Labels": 0, "Gotos": 0, "Choices": 0, "Events": 0, "Checks": 0}
        self.speakers = []

    def error(self, code, line, message):
        self.issues.append({"Severity": "E", "Code": code, "Line": line, "Message": message})

    def warning(self, code, line, message):
        self.issues.append({"Severity": "W", "Code": code, "Line": line, "Message": message})

    @property
    def error_count(self):
        return sum(1 for issue in self.issues if issue["Severity"] == "E")

    @property
    def warning_count(self):
        return sum(1 for issue in self.issues if issue["Severity"] == "W")


def lint_event(line, context, report):
    args = split_event_args(line.args)
    if not args:
        report.error("E06", line.no, u"[event] 没有事件名")
        return
    name = strip_backticks(args[0])
    if not name.startswith("TC_"):
        report.warning("W06", line.no, u"事件 %s 没有 TC_ 前缀，项目桥接层不会处理它" % name)
        return
    if name not in KNOWN_EVENTS:
        report.error("E06", line.no, u"事件 %s 不是项目桥接层处理的 TC_* 事件（已知：%s）" % (
            name, ", ".join(sorted(KNOWN_EVENTS))))
        return
    if len(args) < KNOWN_EVENTS[name]:
        report.error("E06", line.no, u"事件 %s 需要 %d 个参数，实际 %d 个" % (name, KNOWN_EVENTS[name], len(args)))
        return

    if name == "TC_SetFact":
        fact = strip_backticks(args[1])
        if not context.has_literal(fact):
            report.warning("W01", line.no, u"事实 %s 在 Source / Scripts / Config 里找不到同名 literal，疑似拼错" % fact)
        if not re.match(r"^-?\d+$", strip_backticks(args[2])):
            report.error("E06", line.no, u"TC_SetFact 的值必须是整数，实际：%s" % args[2])
    elif name == "TC_TriggerEncounter":
        encounter = strip_backticks(args[1])
        if not context.has_literal(encounter):
            report.warning("W01", line.no, u"遭遇 %s 在 Source / Scripts / Config 里找不到同名 literal，疑似拼错" % encounter)
    elif name == "TC_UnlockCheck":
        check_id = strip_backticks(args[1])
        if check_id not in context.known_check_ids():
            report.error("E07", line.no, u"TC_UnlockCheck 的检定 %s 不在检定表里" % check_id)


def lint_file(path, context):
    report = LintReport(path)
    try:
        with open(path, "r", encoding="utf-8-sig") as handle:
            raw_lines = handle.read().splitlines()
    except (UnicodeDecodeError, OSError) as exc:
        report.error("E01", 0, u"读不出文件或不是 UTF-8 编码：%s" % exc)
        return report

    lines = [classify(raw, no) for no, raw in enumerate(raw_lines, start=1)]

    # ---- 标签表与跳转目标 ----
    labels = {}
    goto_targets = {}
    for line in lines:
        if line.kind == "label":
            report.stats["Labels"] += 1
            key = line.cmd.lower()
            if key in labels:
                report.error("E02", line.no, u"标签 :%s 重复定义（首次出现在第 %d 行）" % (line.cmd, labels[key].no))
            else:
                labels[key] = line
        elif line.kind == "cmd" and line.cmd in ("goto", "gosub"):
            report.stats["Gotos"] += 1
            tokens = line.args.split()
            target = strip_backticks(tokens[0]) if tokens else ""
            goto_targets.setdefault(target.lower(), []).append(line)
            if target.lower() == "end":
                continue  # 内建终点
            if target.lower() not in labels:
                report.error("E03", line.no, u"[%s %s] 的目标标签不存在" % (line.cmd, target))
            elif labels[target.lower()].cmd != target:
                report.warning("W02", line.no, u"[%s %s] 与标签定义 :%s 大小写不一致" % (
                    line.cmd, target, labels[target.lower()].cmd))
    for key, label in labels.items():
        if key not in goto_targets:
            report.warning("W03", label.no, u"标签 :%s 从未被跳转" % label.cmd)

    # ---- 结构：if / else / endif、事件、表达式、元数据、选项 ----
    if_stack = []        # 元素：[if 行, 是否已出现 else]
    check_choice_stack = []  # 元素：[选项行缩进, 是否已见到 LastCheckSuccess 分支]；栈顶即当前所在的检定选项体
    pending_meta = []    # 尚未附着到目标行的 #% 行

    for index, line in enumerate(lines):
        if line.kind == "meta":
            if line.meta_key is None:
                report.warning("W04", line.no, u"无法解析的 #% 元数据行：%s" % line.text)
            else:
                if line.meta_key not in KNOWN_META_KEYS:
                    report.warning("W04", line.no, u"#%s 不是 C++ 读取的元数据键（已知：%s）" % (
                        line.meta_key, ", ".join(sorted(KNOWN_META_KEYS))))
                pending_meta.append(line)
            continue
        if line.kind in INSIGNIFICANT:
            continue

        # 元数据必须紧贴台词 / 选项行
        if pending_meta and line.kind not in ("speaker", "choice"):
            report.error("E10", pending_meta[-1].no, u"#%% 元数据没有附着到台词 / 选项行（下方是%s行）" % (
                KIND_NAMES.get(line.kind, u"其他")))
        line_meta = pending_meta
        pending_meta = []

        while check_choice_stack and line.indent <= check_choice_stack[-1][0]:
            check_choice_stack.pop()

        if line.kind == "cmd":
            if line.cmd not in KNOWN_COMMANDS:
                report.warning("W07", line.no, u"不在已知列表里的命令 %s" % line.text)
            elif line.cmd == "if":
                if_stack.append([line, False])
                bare = unbraced_identifiers(line.args)
                if bare:
                    report.error("E05", line.no, u"表达式变量必须带花括号：{%s}" % "}, {".join(bare))
                if "LastCheckSuccess" in line.args:
                    if not check_choice_stack:
                        report.error("E09", line.no, u"[if {LastCheckSuccess}] 写在了检定选项之外")
                    else:
                        check_choice_stack[-1][1] = True
            elif line.cmd == "else":
                if not if_stack:
                    report.error("E04", line.no, u"[else] 没有配对的 [if]")
                elif if_stack[-1][1]:
                    report.error("E04", line.no, u"同一个 [if] 出现了多个 [else]")
                else:
                    if_stack[-1][1] = True
            elif line.cmd == "endif":
                if if_stack:
                    if_stack.pop()
                else:
                    report.error("E04", line.no, u"[endif] 没有配对的 [if]")
            elif line.cmd == "event":
                report.stats["Events"] += 1
                lint_event(line, context, report)

        elif line.kind == "choice":
            report.stats["Choices"] += 1
            previous = previous_significant(lines, index)
            if previous is None or previous.kind not in ("speaker", "choice", "cmd"):
                report.error("E11", line.no, u"选项行上方没有台词（选项必须挂在某句台词或上一个选项体之后）")

            check_id = None
            for meta in line_meta:
                if meta.meta_key == "CheckId":
                    check_id = strip_backticks(meta.meta_value or "")
            if check_id is not None:
                report.stats["Checks"] += 1
                if check_id not in context.known_check_ids():
                    report.error("E07", line.no, u"CheckId %s 不在检定表里（import_dialogue.py / C++ 兜底表）" % check_id)
                check_choice_stack.append([line.indent, False])
                body = choice_body(lines, index)
                has_success = any(item.kind == "cmd" and item.cmd == "if" and "LastCheckSuccess" in item.args for item in body)
                has_else = any(item.kind == "cmd" and item.cmd == "else" for item in body)
                if not (has_success and has_else):
                    report.error("E08", line.no, u"检定选项必须同时有 [if {LastCheckSuccess}] 与 [else] 两个分支（成功分支%s，失败分支%s）" % (
                        u"有" if has_success else u"缺", u"有" if has_else else u"缺"))

        elif line.kind == "speaker":
            if line.speaker not in report.speakers:
                report.speakers.append(line.speaker)

        elif line.kind == "other":
            # 台词续行：比上一句台词缩进更深
            previous = previous_significant(lines, index)
            if previous is None or previous.kind != "speaker" or line.indent <= previous.indent:
                report.warning("W05", line.no, u"无法归类：既不是台词 / 选项 / 命令 / 标签，也不是台词续行")

    if pending_meta:
        report.error("E10", pending_meta[-1].no, u"文件末尾的 #% 元数据没有附着到任何台词 / 选项行")
    for open_if, _ in if_stack:
        report.error("E04", open_if.no, u"[if] 没有闭合（缺少 [endif]）")
    return report


def display_path(path):
    """相对工程根显示；跨盘符（如临时目录里的测试文件）时退回绝对路径"""
    try:
        return os.path.relpath(path, PROJECT_DIR).replace("\\", "/")
    except ValueError:
        return path.replace("\\", "/")


def main(argv=None):
    try:
        sys.stdout.reconfigure(errors="replace")
    except (AttributeError, ValueError):
        pass

    parser = argparse.ArgumentParser(description=u"TheChiBaCity SUDS 对话脚本 Lint")
    parser.add_argument("paths", nargs="*", help=u"默认：Content/Dialogue/*.sud")
    parser.add_argument("--strict", action="store_true", help=u"警告也按失败处理")
    parser.add_argument("--json", action="store_true", help=u"输出 JSON")
    args = parser.parse_args(argv)

    paths = args.paths
    if not paths:
        if not os.path.isdir(DIALOGUE_DIR):
            print(u"[SUDS Lint] 找不到对话目录：%s" % DIALOGUE_DIR)
            return 2
        paths = sorted(
            os.path.join(DIALOGUE_DIR, name) for name in os.listdir(DIALOGUE_DIR) if name.lower().endswith(".sud")
        )
    if not paths:
        print(u"[SUDS Lint] 没有找到 .sud 文件")
        return 2

    context = ProjectContext()
    reports = [lint_file(path, context) for path in paths]

    total_errors = sum(report.error_count for report in reports)
    total_warnings = sum(report.warning_count for report in reports)
    failed = total_errors > 0 or (args.strict and total_warnings > 0)

    if args.json:
        print(json.dumps({
            "Status": "FAIL" if failed else "PASS",
            "ErrorCount": total_errors,
            "WarningCount": total_warnings,
            "Files": [
                {
                    "Path": display_path(report.path),
                    "Errors": report.error_count,
                    "Warnings": report.warning_count,
                    "Stats": report.stats,
                    "Speakers": report.speakers,
                    "Issues": report.issues,
                }
                for report in reports
            ],
        }, ensure_ascii=False, indent=2))
        return 1 if failed else 0

    for report in reports:
        rel = display_path(report.path)
        print(u"[SUDS Lint] %s" % rel)
        if report.speakers:
            print(u"  参与者：%s" % ", ".join(report.speakers))
        print(u"  标签 %d / 跳转 %d / 选项 %d（其中检定 %d）/ 事件 %d" % (
            report.stats["Labels"], report.stats["Gotos"], report.stats["Choices"], report.stats["Checks"], report.stats["Events"]))
        for issue in sorted(report.issues, key=lambda item: (item["Line"], item["Code"])):
            print(u"  %s  %s(%d): [%s] %s" % (
                issue["Severity"], os.path.basename(report.path), issue["Line"], issue["Code"], issue["Message"]))
        if not report.issues:
            print(u"  OK")

    print(u"[SUDS Lint] %d 个文件，%d 错误，%d 警告 -> %s" % (
        len(reports), total_errors, total_warnings, u"FAIL" if failed else u"PASS"))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
