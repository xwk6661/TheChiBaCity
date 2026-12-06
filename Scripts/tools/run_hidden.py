# -*- coding: utf-8 -*-
"""在隐藏 Windows 桌面上启动 UE 编辑器/游戏进程，避免抢用户前台焦点。

背景：本项目烘焙/视觉探针/截图需要 UnrealEditor（RHI），但用户前台可能在打游戏。
`-unattended` 仍会创建 Slate 窗口；本脚本用 CreateDesktop + STARTUPINFO.lpDesktop
把进程放到独立桌面，窗口不会出现在当前桌面，同时以 BELOW_NORMAL 优先级运行。

用法：
  python Scripts/tools/run_hidden.py "<完整命令行>"
示例：
  python Scripts/tools/run_hidden.py '"D:\\UnrealEngine\\UE_5.6\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe" "E:\\...\\TheChiBaCity.uproject" -ExecutePythonScript="E:\\...\\bake_vs_dockyard.py" -unattended -nosplash -stdout -abslog="E:\\...\\Saved\\bake.log"'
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
    if len(sys.argv) < 2:
        print("usage: run_hidden.py <command_line>")
        return 2
    command_line = " ".join(sys.argv[1:])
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
        print("started pid=%d on desktop=%s" % (pi.dwProcessId, desktop_name))
        sys.stdout.flush()
        kernel32.WaitForSingleObject(pi.hProcess, 0xFFFFFFFF)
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
