"""Exercise the installed Windows app with UI Automation. Requires pywinauto and Pillow."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time

from PIL import ImageGrab
from pywinauto import Application, Desktop, keyboard, mouse
import win32api
import win32con
import win32gui


def wait(check, timeout=12):
    until = time.monotonic() + timeout
    while time.monotonic() < until:
        result = check()
        if result:
            return result
        time.sleep(0.08)
    raise AssertionError(f"Timed out waiting for {check}")


def capture(window, path):
    image = ImageGrab.grab(window=window.handle)
    left, top, _, _ = win32gui.GetWindowRect(window.handle)
    x, y = win32gui.ClientToScreen(window.handle, (0, 0))
    _, _, w, h = win32gui.GetClientRect(window.handle)
    if image.size != (w, h):
        image = image.crop((x-left, y-top, x-left+w, y-top+h))
    # Keep the native client area as it is: 1080 x 720 by default.
    image.save(path)


def check_panel_positions(window):
    inspector = window.child_window(title="Step inspector display", control_type="ComboBox")
    viewer = window.child_window(title="Viewer display", control_type="ComboBox")
    inspector.wait("visible")
    viewer.wait("visible")
    wait(lambda: inspector.rectangle().top < viewer.rectangle().top)


def exercise(exe, images, smoke):
    images.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as local_app_data:
        environment = os.environ.copy()
        environment["SMARTFLOW_TEST_DATA_DIR"] = local_app_data

        def launch():
            proc = subprocess.Popen([exe], env=environment)
            app = Application(backend="uia").connect(process=proc.pid, timeout=10)
            window = app.window(title="SmartFlow Sandbox")
            window.wait("visible", timeout=12)
            window = app.window(handle=window.handle)
            if not smoke:
                window.set_focus()
            return proc, window

        def saved():
            # The recovery file is a project: view state per graph, panel layout shared.
            path = Path(local_app_data, "workspace.json")
            if not path.is_file():
                return {}
            state = json.loads(path.read_text(encoding="utf-8")).get("workspace", {})
            view = state.get("graphs", {}).get(state.get("active"), {})
            return {"viewport": view.get("viewport", {}), "column": state.get("column"),
                    "row": state.get("row"), "panels": state.get("panels")}

        proc, window = launch()
        try:
            run = window.child_window(title="Run pipeline", control_type="Button")
            run.wait("visible")
            if not smoke:
                capture(window, images / "native-default.png")
            run.invoke()
            wait(lambda: window.child_window(title="21", control_type="Text").exists(timeout=0))
            if smoke:
                window.close()
                assert proc.wait(timeout=8) == 0
                print("Installed Windows desktop: result 21 and clean exit passed.")
                return
            canvas = window.child_window(title="Graph canvas")
            bounds = canvas.rectangle()
            window.set_focus()
            canvas.set_focus()
            win32api.SetCursorPos((bounds.left+100, bounds.top+135))
            coords = win32api.MAKELONG(bounds.left+100, bounds.top+135)
            for _ in range(3):
                win32gui.SendMessage(window.handle, win32con.WM_MOUSEWHEEL, win32api.MAKELONG(0, -120 & 0xffff), coords)
                time.sleep(.1)
            wait(lambda: round(saved().get("viewport", {}).get("scale", 0)*100) == 53)
            before_pan = saved()["viewport"]["x"]
            # Click an empty part of the canvas to give it native keyboard focus.
            mouse.click(coords=(bounds.left + 100, bounds.top + 260))
            keyboard.send_keys("{LEFT}")
            wait(lambda: abs(saved()["viewport"]["x"] - before_pan - 45) < 1e-8)
            split = window.child_window(title="Resize columns")
            split.click_input()
            keyboard.send_keys("{RIGHT}")
            wait(lambda: saved().get("column") == 59)
            split = window.child_window(title="Resize rows")
            split.click_input()
            keyboard.send_keys("{UP}")
            wait(lambda: saved().get("row") == 60)
            selector = window.child_window(title="Viewer display", control_type="ComboBox")
            selector.click_input()
            popup = Desktop(backend="uia").window(process=proc.pid, class_name="QComboBoxPrivateContainer")
            inspector = popup.child_window(title="Step inspector", control_type="ListItem")
            inspector.wait("visible")
            # Keep focus on the popup list and confirm the highlighted item before activating it.
            choices = [item.window_text() for item in popup.descendants(control_type="ListItem")]
            popup.type_keys("{HOME}" + "{DOWN}" * choices.index("Step inspector"), set_foreground=False)
            wait(inspector.has_keyboard_focus)
            popup.type_keys("{ENTER}", set_foreground=False)
            wait(lambda: saved().get("panels") == ["graph", "inspector", "gantt", "viewer"])
            check_panel_positions(window)
            expected = saved()
            capture(window, images / "native-edited.png")
            window.close()
            assert proc.wait(timeout=8) == 0
            proc, window = launch()
            wait(lambda: window.child_window(title="53%", control_type="Text").exists(timeout=0))
            check_panel_positions(window)
            assert saved() == expected
            window.child_window(title="Run pipeline", control_type="Button").invoke()
            wait(lambda: window.child_window(title="21", control_type="Text").exists(timeout=0))
            window.close()
            assert proc.wait(timeout=8) == 0
            print("Installed Windows desktop: result 21, 53% zoom, 59/60 split, inspector swap, close/reopen and rerun passed.")
        finally:
            if proc.poll() is None:
                proc.terminate()
                proc.wait(timeout=8)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    parser.add_argument("images", type=Path)
    parser.add_argument("--smoke", action="store_true", help="Run Number scale and close the app.")
    options = parser.parse_args()
    exercise(options.executable.resolve(), options.images, options.smoke)

