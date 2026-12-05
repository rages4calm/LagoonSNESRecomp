"""Run a test process on a separate, invisible Windows desktop.

Windows a process creates there (game windows, real-GPU renderers, Companion
dialogs) are never shown on the owner's screen and cannot take focus, so
tests can run while he works. The approach follows the Illusion of Gaia
project's hidden_run helper.

Library use mirrors subprocess.run: run(args, cwd, env, stdout, timeout)
with stdout an open file (stderr goes to the same file); a non-zero exit
status or a timeout raises.

Command line:
  python tools/hidden_run.py [--timeout SECONDS] [--log FILE] [--cwd DIR] -- program args...

Use this for anything that opens a window: Companion UI checks, windowed or
borderless-fullscreen game runs, real-GPU captures and frame-pacing
measurements. Pure --headless runs don't open windows and don't need it,
but are fine to run through it too.
"""
import argparse
import ctypes
import msvcrt
import os
from pathlib import Path
import subprocess
import sys
from ctypes import wintypes

k32 = ctypes.WinDLL("kernel32", use_last_error=True)
u32 = ctypes.WinDLL("user32", use_last_error=True)
DESKTOP = "LagoonHeadlessTests"


class STARTUPINFO(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("lpReserved", wintypes.LPWSTR), ("lpDesktop", wintypes.LPWSTR),
                ("lpTitle", wintypes.LPWSTR), ("dwX", wintypes.DWORD), ("dwY", wintypes.DWORD),
                ("dwXSize", wintypes.DWORD), ("dwYSize", wintypes.DWORD), ("dwXCountChars", wintypes.DWORD),
                ("dwYCountChars", wintypes.DWORD), ("dwFillAttribute", wintypes.DWORD), ("dwFlags", wintypes.DWORD),
                ("wShowWindow", wintypes.WORD), ("cbReserved2", wintypes.WORD), ("lpReserved2", ctypes.c_void_p),
                ("hStdInput", wintypes.HANDLE), ("hStdOutput", wintypes.HANDLE), ("hStdError", wintypes.HANDLE)]


class PROCESS_INFORMATION(ctypes.Structure):
    _fields_ = [("hProcess", wintypes.HANDLE), ("hThread", wintypes.HANDLE),
                ("dwProcessId", wintypes.DWORD), ("dwThreadId", wintypes.DWORD)]


u32.CreateDesktopW.restype = wintypes.HANDLE
u32.CreateDesktopW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR, ctypes.c_void_p, wintypes.DWORD,
                               wintypes.DWORD, ctypes.c_void_p]
u32.CloseDesktop.argtypes = [wintypes.HANDLE]
k32.CreateProcessW.argtypes = [wintypes.LPCWSTR, wintypes.LPWSTR, ctypes.c_void_p, ctypes.c_void_p, wintypes.BOOL,
                               wintypes.DWORD, ctypes.c_void_p, wintypes.LPCWSTR, ctypes.POINTER(STARTUPINFO),
                               ctypes.POINTER(PROCESS_INFORMATION)]
k32.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
k32.GetExitCodeProcess.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD)]
k32.TerminateProcess.argtypes = [wintypes.HANDLE, wintypes.UINT]
k32.CloseHandle.argtypes = [wintypes.HANDLE]
k32.SetHandleInformation.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.DWORD]

GENERIC_ALL = 0x10000000
HANDLE_FLAG_INHERIT = 1
STARTF_USESTDHANDLES = 0x100
CREATE_UNICODE_ENVIRONMENT = 0x400


def run(args, cwd, env, stdout, timeout):
    desk = u32.CreateDesktopW(DESKTOP, None, None, 0, GENERIC_ALL, None)  # reused if it already exists
    if not desk:
        raise OSError(ctypes.get_last_error(), "CreateDesktopW")
    try:
        handle = msvcrt.get_osfhandle(stdout.fileno())
        k32.SetHandleInformation(handle, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT)
        si = STARTUPINFO()
        si.cb = ctypes.sizeof(si)
        si.lpDesktop = DESKTOP
        si.dwFlags = STARTF_USESTDHANDLES
        si.hStdOutput = si.hStdError = handle
        pi = PROCESS_INFORMATION()
        block = "".join(f"{k}={v}\0" for k, v in (env if env is not None else os.environ).items()) + "\0"
        command = ctypes.create_unicode_buffer(subprocess.list2cmdline([str(a) for a in args]))
        if not k32.CreateProcessW(None, command, None, None, True, CREATE_UNICODE_ENVIRONMENT,
                                  ctypes.c_wchar_p(block), str(cwd), ctypes.byref(si), ctypes.byref(pi)):
            raise OSError(ctypes.get_last_error(), "CreateProcessW")
        try:
            if k32.WaitForSingleObject(pi.hProcess, int(timeout * 1000)) != 0:
                k32.TerminateProcess(pi.hProcess, 1)
                raise subprocess.TimeoutExpired(args, timeout)
            code = wintypes.DWORD()
            k32.GetExitCodeProcess(pi.hProcess, ctypes.byref(code))
            if code.value:
                raise subprocess.CalledProcessError(code.value, args)
        finally:
            k32.CloseHandle(pi.hThread)
            k32.CloseHandle(pi.hProcess)
    finally:
        u32.CloseDesktop(desk)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--timeout", type=float, default=600)
    parser.add_argument("--log", type=Path, help="Write the program's output here (default: print it afterwards).")
    parser.add_argument("--cwd", type=Path, default=Path.cwd())
    parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    command = args.command[1:] if args.command[:1] == ["--"] else args.command
    if not command:
        parser.error("Give the program to run after --.")
    log = args.log or Path(os.environ.get("TEMP", ".")) / f"hidden-run-{os.getpid()}.log"
    try:
        with log.open("w") as output:
            run(command, args.cwd, None, output, args.timeout)
        status = 0
    except subprocess.CalledProcessError as error:
        status = error.returncode
    except subprocess.TimeoutExpired:
        print(f"Timed out after {args.timeout:g} s.", file=sys.stderr)
        status = 124
    if not args.log:
        sys.stdout.write(log.read_text(errors="replace"))
        log.unlink(missing_ok=True)
    return status


if __name__ == "__main__":
    sys.exit(main())
