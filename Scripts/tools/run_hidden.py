# -*- coding: utf-8 -*-
"""在隐藏 Windows 桌面上启动 UE 编辑器/游戏进程，避免抢用户前台焦点。

背景：本项目烘焙/视觉探针/截图需要 UnrealEditor（RHI），但用户前台可能在打游戏。
`-unattended` 仍会创建 Slate 窗口；本脚本用 CreateDesktop + STARTUPINFO.lpDesktop
把进程放到独立桌面，窗口不会出现在当前桌面，同时以 BELOW_NORMAL 优先级运行。

用法：
  python Scripts/tools/run_hidden.py [--timeout=<秒>] [--grace=<秒>] "<完整命令行>"
示例：
  python Scripts/tools/run_hidden.py '"D:\\UnrealEngine\\UE_5.6\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe" "E:\\...\\TheChiBaCity.uproject" -ExecutePythonScript="E:\\...\\bake_vs_dockyard.py" -unattended -nosplash -stdout -abslog="E:\\...\\Saved\\bake.log"'

为什么需要 --timeout（2026-12-07 实测踩坑）：
  Python 脚本收尾 os._exit(0) 后，UE 编辑器进程有时并不会真正退出（隐藏桌面上
  Slate/渲染线程的退出路径会阻塞），WaitForSingleObject 会无限等下去，把整条流水线卡死。
  给定 --timeout 后，超时即 TerminateProcess，返回码 124，日志与产物仍然保留。
"""
import ctypes
import sys
from ctypes import wintypes

user32 = ctypes.WinDLL("user32", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)

GENERIC_ALL = 0x10000000
CREATE_NO_WINDOW = 0x08000000
BELOW_NORMAL_PRIORITY_CLASS = 0x00004000


class STARTUPINFO(ctypes.Structure):
    _fields_ = [
        ("cb", wintypes.DWORD),
        ("lpReserved", wintypes.LPWSTR),
        ("lpDesktop", wintypes.LPWSTR),
        ("lpTitle", wintypes.LPWSTR),
        ("dwX", wintypes.DWORD),
        ("dwY", wintypes.DWORD),
        ("dwXSize", wintypes.DWORD),
        ("dwYSize", wintypes.DWORD),
        ("dwXCountChars", wintypes.DWORD),
        ("dwYCountChars", wintypes.DWORD),
        ("dwFillAttribute", wintypes.DWORD),
        ("dwFlags", wintypes.DWORD),
        ("wShowWindow", wintypes.WORD),
        ("cbReserved2", wintypes.WORD),
        ("lpReserved2", ctypes.POINTER(ctypes.c_byte)),
        ("hStdInput", wintypes.HANDLE),
        ("hStdOutput", wintypes.HANDLE),
        ("hStdError", wintypes.HANDLE),
    ]


class PROCESS_INFORMATION(ctypes.Structure):
    _fields_ = [
        ("hProcess", wintypes.HANDLE),
        ("hThread", wintypes.HANDLE),
        ("dwProcessId", wintypes.DWORD),
        ("dwThreadId", wintypes.DWORD),
    ]


def main():
    args = sys.argv[1:]
    timeout_s = 0.0
    grace_s = 5.0
    while args and args[0].startswith("--"):
        flag = args[0]
        if flag.startswith("--timeout="):
            timeout_s = float(flag.split("=", 1)[1])
        elif flag.startswith("--grace="):
            grace_s = float(flag.split("=", 1)[1])
        else:
            print("unknown flag: %s" % flag)
            return 2
        args = args[1:]
    if not args:
        print("usage: run_hidden.py [--timeout=<sec>] [--grace=<sec>] <command_line>")
        return 2
    command_line = " ".join(args)
    desktop_name = "TCBackgroundDesktop"
    hdesk = user32.CreateDesktopW(desktop_name, None, None, 0, GENERIC_ALL, None)
    if not hdesk:
        print("CreateDesktopW failed: %s" % ctypes.get_last_error())
        return 3
    try:
        si = STARTUPINFO()
        si.cb = ctypes.sizeof(STARTUPINFO)
        si.lpDesktop = desktop_name
        si.dwFlags = 0
        pi = PROCESS_INFORMATION()
        flags = CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS
        ok = kernel32.CreateProcessW(
            None, command_line, None, None, True, flags, None,
            None, ctypes.byref(si), ctypes.byref(pi))
        if not ok:
            print("CreateProcessW failed: %s" % ctypes.get_last_error())
            return 4
        print("started pid=%d on desktop=%s timeout=%.0fs" % (pi.dwProcessId, desktop_name, timeout_s))
        sys.stdout.flush()
        wait_ms = 0xFFFFFFFF if timeout_s <= 0 else int((timeout_s + grace_s) * 1000)
        waited = kernel32.WaitForSingleObject(pi.hProcess, wait_ms)
        # WAIT_TIMEOUT = 0x102：脚本产物已落盘，但编辑器卡在退出路径，强制收尸
        if waited == 0x102:
            print("timeout after %.0fs, terminating pid=%d" % (timeout_s + grace_s, pi.dwProcessId))
            sys.stdout.flush()
            kernel32.TerminateProcess(pi.hProcess, 124)
            kernel32.WaitForSingleObject(pi.hProcess, 10000)
        code = wintypes.DWORD(0)
        kernel32.GetExitCodeProcess(pi.hProcess, ctypes.byref(code))
        kernel32.CloseHandle(pi.hThread)
        kernel32.CloseHandle(pi.hProcess)
        print("exit code=%d" % code.value)
        return int(code.value)
    finally:
        user32.CloseDesktop(hdesk)


if __name__ == "__main__":
    sys.exit(main())
