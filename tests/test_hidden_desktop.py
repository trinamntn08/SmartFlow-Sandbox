"""Verify Windows test isolation with native desktop and process handles."""

import ctypes
from ctypes import wintypes
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest

if sys.platform != "win32":
    raise unittest.SkipTest("The desktop launcher is Windows-only")

DESKTOP_READOBJECTS = 0x0001
SYNCHRONIZE = 0x00100000
UOI_NAME = 2
WS_VISIBLE = 0x10000000
WS_POPUP = 0x80000000

user32 = ctypes.WinDLL("user32", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)

user32.GetDesktopWindow.restype = wintypes.HWND
user32.GetThreadDesktop.argtypes = [wintypes.DWORD]
user32.GetThreadDesktop.restype = wintypes.HANDLE
user32.OpenInputDesktop.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
user32.OpenInputDesktop.restype = wintypes.HANDLE
user32.CloseDesktop.argtypes = [wintypes.HANDLE]
user32.CreateWindowExW.argtypes = [
    wintypes.DWORD, wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.DWORD,
    ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
    wintypes.HWND, wintypes.HMENU, wintypes.HINSTANCE, ctypes.c_void_p,
]
user32.CreateWindowExW.restype = wintypes.HWND
user32.DestroyWindow.argtypes = [wintypes.HWND]
user32.IsWindowVisible.argtypes = [wintypes.HWND]
enum_window_callback = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
user32.EnumDesktopWindows.argtypes = [wintypes.HANDLE, enum_window_callback, wintypes.LPARAM]
user32.GetUserObjectInformationW.argtypes = [
    wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD,
    ctypes.POINTER(wintypes.DWORD),
]
kernel32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
kernel32.OpenProcess.restype = wintypes.HANDLE
kernel32.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
kernel32.CloseHandle.argtypes = [wintypes.HANDLE]


def desktop_name(handle):
    name = ctypes.create_unicode_buffer(256)
    if not user32.GetUserObjectInformationW(handle, UOI_NAME, name, ctypes.sizeof(name), None):
        raise ctypes.WinError(ctypes.get_last_error())
    return name.value


def thread_desktop():
    user32.GetDesktopWindow()
    return desktop_name(user32.GetThreadDesktop(kernel32.GetCurrentThreadId()))


def desktop_windows(desktop):
    windows = set()

    @enum_window_callback
    def record(window, _):
        windows.add(window)
        return True

    if not user32.EnumDesktopWindows(desktop, record, 0):
        raise ctypes.WinError(ctypes.get_last_error())
    return windows


def inspect_input_desktop(window=None):
    handle = user32.OpenInputDesktop(0, False, DESKTOP_READOBJECTS)
    if not handle:
        # The input desktop can be inaccessible when the session is locked.
        if ctypes.get_last_error() == 5:
            return None, None
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        contains_window = window is not None and window in desktop_windows(handle)
        return desktop_name(handle), contains_window
    finally:
        user32.CloseDesktop(handle)


def probe_window():
    window = user32.CreateWindowExW(
        0, "STATIC", "SmartFlow test window", WS_POPUP | WS_VISIBLE,
        0, 0, 1, 1, None, None, None, None,
    )
    if not window:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        desktop = user32.GetThreadDesktop(kernel32.GetCurrentThreadId())
        visible = bool(user32.IsWindowVisible(window)) and window in desktop_windows(desktop)
        input_name, on_input = inspect_input_desktop(window)
        return visible, input_name, on_input
    finally:
        user32.DestroyWindow(window)


def probe_command(*args):
    return [sys.executable, "-B", str(Path(__file__).resolve()), *args]


class HiddenDesktopTests(unittest.TestCase):
    def test_isolation_and_command_contract(self):
        caller_desktop = thread_desktop()
        caller_input, _ = inspect_input_desktop()
        arguments = ["", "two words", 'literal "quote"', "trailing slash \\", "雪"]
        with tempfile.TemporaryDirectory(prefix="SmartFlow 雪 ") as directory:
            result = subprocess.run(
                [*launcher, *probe_command("--probe", *arguments)],
                cwd=directory, env={**os.environ, "SMARTFLOW_DESKTOP_TEST": "inherited"},
                capture_output=True, encoding="utf-8", timeout=15,
            )
            self.assertEqual(result.returncode, 23, result.stderr)
            observation = json.loads(result.stdout)
            self.assertNotEqual(observation["desktop"], caller_desktop)
            self.assertNotEqual(observation["desktop"], observation["input"])
            self.assertTrue(observation["window_visible"])
            if observation["input"] is not None:
                self.assertFalse(observation["window_on_input"])
            self.assertEqual(observation["desktop"], observation["descendant"])
            self.assertEqual(observation["arguments"], arguments)
            self.assertEqual(observation["cwd"], directory)
            self.assertEqual(observation["environment"], "inherited")
            self.assertEqual(result.stderr, "probe stderr\n")
        self.assertEqual(inspect_input_desktop()[0], caller_input)

    def test_launch_error(self):
        with tempfile.TemporaryDirectory() as directory:
            missing = str(Path(directory, "missing executable.exe"))
            result = subprocess.run([*launcher, missing], capture_output=True, timeout=15)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b"CreateProcess", result.stderr)

    def test_cancellation_closes_descendants(self):
        with tempfile.TemporaryDirectory() as directory:
            marker = Path(directory, "pid")
            process = subprocess.Popen([*launcher, *probe_command("--wait", str(marker))])
            try:
                deadline = time.monotonic() + 10
                while not marker.exists() and process.poll() is None and time.monotonic() < deadline:
                    time.sleep(0.03)
                self.assertTrue(marker.exists(), f"Probe exited with {process.poll()} before starting its child")
                pid = int(marker.read_text(encoding="ascii"))
                handle = kernel32.OpenProcess(SYNCHRONIZE, False, pid)
                self.assertTrue(handle, "Probe descendant did not start")
                try:
                    process.kill()
                    process.wait(timeout=5)
                    self.assertEqual(kernel32.WaitForSingleObject(handle, 5000), 0)
                finally:
                    kernel32.CloseHandle(handle)
            finally:
                if process.poll() is None:
                    process.kill()
                    process.wait(timeout=5)


if __name__ == "__main__":
    if sys.argv[1] == "--desktop-name":
        print(thread_desktop())
    elif sys.argv[1] == "--probe":
        descendant = subprocess.check_output(probe_command("--desktop-name"), text=True)
        desktop = thread_desktop()
        visible, input_name, on_input = probe_window()
        print(json.dumps({
            "desktop": desktop,
            "input": input_name,
            "window_visible": visible,
            "window_on_input": on_input,
            "descendant": descendant.strip(),
            "arguments": sys.argv[2:],
            "cwd": os.getcwd(),
            "environment": os.environ.get("SMARTFLOW_DESKTOP_TEST"),
        }))
        print("probe stderr", file=sys.stderr)
        sys.exit(23)
    elif sys.argv[1] == "--wait":
        descendant = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(30)"])
        marker = Path(sys.argv[2])
        temporary = marker.with_suffix(".tmp")
        temporary.write_text(str(descendant.pid), encoding="ascii")
        temporary.replace(marker)
        descendant.wait()
    else:
        launcher = [] if sys.argv[1] == "--direct" else [str(Path(sys.argv[1]).resolve())]
        unittest.main(argv=[sys.argv[0], *sys.argv[2:]])
