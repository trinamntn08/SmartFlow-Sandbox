"""Check production includes and the targets exported by the SDK."""

import argparse
from pathlib import Path
import re
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)
ALLOWED = {
    "log": set(),
    "logCrash": {"log"},
    "logModel": {"log"},
    "logPanel": {"log", "logModel"},
    "model": set(),
    "persistence": {"model"},
    "execution": {"model"},
    "adapter": {"model"},
    "state": {"model", "persistence", "execution", "logModel"},
    "ui": {"model", "persistence", "execution", "state", "logModel", "logPanel"},
    "runtime": {"model", "adapter"},
    "demo": {"model", "adapter", "runtime"},
    "runner": {"model", "persistence", "execution", "runtime", "demo"},
    "desktop": {"model", "persistence", "execution", "ui", "runtime", "demo", "log", "logCrash"},
}
PUBLIC_TYPES = Path("include/smartflow/types.h")
PUBLIC_AGGREGATE = "smartflow/flow.h"
PRIVATE_WORKSPACE_INCLUDES = {
    Path("src/flow/execution/runStatus.h"),
    Path("src/flow/graphTypes.h"),
    Path("src/flow/persistence/jsonFile.h"),
    Path("src/flow/persistence/projectView.h"),
}
HEADLESS_QT = {"log", "logCrash", "logModel", "model", "persistence", "execution", "adapter", "state", "runtime"}


def layer(path):
    parts = path.parts
    if path == PUBLIC_TYPES:
        return "model"
    if parts[1] == "applog":
        if path.stem == "logModel":
            return "logModel"
        return {"crash": "logCrash", "panel": "logPanel"}.get(parts[2], "log")
    if parts[1] == "flow":
        if parts[2] in {"persistence", "execution"}:
            return parts[2]
        return "adapter" if path.stem in {"pythonOperation", "processOperation"} else "model"
    if parts[1] == "workspace":
        return "ui" if parts[2] == "ui" else "state"
    if parts[1] == "app":
        return "desktop" if path.stem == "desktopDemo" else parts[2]
    return parts[1]


def resolve_header(source, name, headers, public, target_includes):
    if name.startswith("smartflow/"):
        return public.get(Path(name).name)
    if name.startswith("applog/"):
        return Path("src") / name
    resolved = (ROOT / source.parent / name).resolve()
    if resolved.is_relative_to(ROOT):
        relative = resolved.relative_to(ROOT)
        if relative in headers:
            return relative
    return target_includes.get(name)


def include_issue(source, name, target, gui_headers, concurrent_headers):
    owner = layer(source)
    if name == PUBLIC_AGGREGATE:
        return "use the specific SmartFlow header in production code"
    if owner in HEADLESS_QT and (name in gui_headers or name.startswith(("QtGui/", "QtWidgets/"))):
        return f"{owner} must compile without Qt Gui and Widgets"
    if owner in HEADLESS_QT - {"state"} and (name in concurrent_headers or name.startswith("QtConcurrent/")):
        return f"{owner} must compile without Qt Concurrent"
    if target is None:
        return ""
    dependency = layer(target)
    if dependency != owner and dependency not in ALLOWED[owner]:
        return f"{owner} cannot include {dependency} ({target.as_posix()})"
    if owner in {"state", "ui"} and target.parts[:2] == ("src", "flow"):
        if not name.startswith("smartflow/") and target not in PRIVATE_WORKSPACE_INCLUDES:
            return f"use the public Flow header for {target.as_posix()}"
    return ""


def exported_targets(cmake):
    declarations = re.findall(r"\binstall\s*\(\s*TARGETS\s+([^)]*)\)", cmake, re.IGNORECASE | re.DOTALL)
    exports = set()
    for declaration in declarations:
        words = declaration.split()
        if "EXPORT" in words:
            exports.update(words[:words.index("EXPORT")])
    return exports


def verify_checker():
    state = Path("src/workspace/workspaceState.cpp")
    core = Path("src/flow/graphData.cpp")
    widget = Path("src/workspace/ui/workflowWorkspaceWidget.h")
    demo = Path("src/app/demo/demo.h")
    log = Path("src/applog/session.h")
    public = {widget.name: widget}
    checks = [
        (state, "smartflow/workflowWorkspaceWidget.h", widget),
        (state, "smartflow/detail/workflowWorkspaceWidget.h", widget),
        (state, "../app/demo/demo.h", demo),
        (core, "QtGui/QImage", None),
        (core, "QImage", None),
        (state, "applog/session.h", log),
        (state, "applog/panel/logPanelWidget.h", Path("src/applog/panel/logPanelWidget.h")),
        (log, "smartflow/workflowWorkspaceWidget.h", widget),
    ]
    for source, name, target in checks:
        resolved = resolve_header(source, name, {demo}, public, {})
        if resolved != target or not include_issue(source, name, target, {"QImage"}, set()):
            raise RuntimeError(f"boundary rule failed to catch {source.as_posix()} including {name}")
    sample = "install(TARGETS Flow WorkspaceStateObjects EXPORT SmartFlowTargets ARCHIVE DESTINATION lib)"
    if exported_targets(sample) != {"Flow", "WorkspaceStateObjects"}:
        raise RuntimeError("export rule failed to detect a private target")


def qt_headers(qmake):
    prefix = Path(subprocess.check_output([qmake, "-query", "QT_INSTALL_HEADERS"], text=True).strip())

    def names(module):
        return {entry.name for entry in (prefix / module).iterdir() if entry.is_file()}

    return names("QtGui") | names("QtWidgets"), names("QtConcurrent")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qmake", required=True, help="qmake from the Qt kit used by CMake")
    arguments = parser.parse_args()
    verify_checker()
    gui, concurrent = qt_headers(arguments.qmake)
    sources = {path.relative_to(ROOT) for path in (ROOT / "src").rglob("*") if path.suffix in {".cpp", ".h"}}
    headers = {path for path in sources if path.suffix == ".h"} | {PUBLIC_TYPES}
    public_names = {path.name for path in (ROOT / "include/smartflow").glob("*.h")}
    public = {path.name: path for path in headers if path.name in public_names}
    target_includes = {
        path.name: path for path in headers
        if path.parts[1] == "runtime" or path.parts[1:3] in {("app", "demo"), ("app", "desktop")}
    }

    issues = []
    for source in sorted(sources):
        content = (ROOT / source).read_text(encoding="utf-8-sig")
        for match in INCLUDE.finditer(content):
            name = match[1]
            dependency = resolve_header(source, name, headers, public, target_includes)
            issue = include_issue(source, name, dependency, gui, concurrent)
            if issue:
                line = content.count("\n", 0, match.start()) + 1
                issues.append(f"{source.as_posix()}:{line}: {issue}")
    build_files = [ROOT / "CMakeLists.txt", *sorted((ROOT / "src").rglob("CMakeLists.txt"))]
    expected = {"Flow", "WorkflowWorkspaceWidget"}
    exports = set().union(*(exported_targets(path.read_text(encoding="utf-8")) for path in build_files))
    if exports != expected:
        issues.append(f"The build files export {sorted(exports)}. Expected {sorted(expected)}.")
    if issues:
        print("\n".join(issues), file=sys.stderr)
        return 1
    print("SmartFlow production include boundaries and SDK exports passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
