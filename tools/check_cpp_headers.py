"""Check the C++ header layout.

Every production .cpp under src/ has a matching .h next to it and includes it first. A public header in
include/smartflow/ only forwards to <smartflow/detail/NAME.h>, where NAME.h is a header under src/.
CMakeLists.txt must register that src/ header with smartflow_public_header() so the install carries it.
types.h (shared aliases) and flow.h (includes the headless API) are the exceptions.
"""

from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[1]
source = root / "src"
public = root / "include" / "smartflow"
entry_points = {
    Path("app/desktop/main.cpp"),
    Path("app/runner/main.cpp"),
}
public_exceptions = {"types.h", "flow.h"}
errors = []


def code_lines(text):
    without_comments = re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)
    return [line.strip() for line in without_comments.splitlines() if line.strip()]


for header in sorted([*source.rglob("*.h"), *public.glob("*.h")]):
    if not re.fullmatch(r"[a-z][a-zA-Z0-9]*", header.stem):
        errors.append(f"{header.relative_to(root)}: filename must use lower camel case")

for cpp in sorted(source.rglob("*.cpp")):
    relative = cpp.relative_to(source)
    if relative in entry_points:
        continue
    if not re.fullmatch(r"[a-z][a-zA-Z0-9]*", cpp.stem):
        errors.append(f"src/{relative}: filename must use lower camel case")
    header = cpp.with_suffix(".h")
    if not header.is_file():
        errors.append(f"src/{relative}: missing {header.name} next to it")
        continue
    declarations = [line for line in code_lines(header.read_text(encoding="utf-8-sig")) if not line.startswith("#")]
    if not declarations:
        errors.append(f"{header.relative_to(root)}: declare this module's types or functions here")
    first_line = cpp.read_text(encoding="utf-8-sig").splitlines()[0:1]
    if first_line != [f'#include "{header.name}"']:
        errors.append(f'src/{relative}: first line must be #include "{header.name}"')

source_headers = {header.name for header in source.rglob("*.h")}
cmake = (root / "CMakeLists.txt").read_text(encoding="utf-8")
registered = {Path(path).name for path in re.findall(r"smartflow_public_header\(([^)$]+)\)", cmake)}
for variable, items, pattern in re.findall(
        r"foreach\((\w+) IN ITEMS ([^)]*)\)\s*smartflow_public_header\(([^)]*)\)", cmake):
    registered.update(Path(pattern.replace("${" + variable + "}", item)).name for item in items.split())
for header in sorted(public.glob("*.h")):
    if header.name in public_exceptions:
        continue
    expected = ["#pragma once", f"#include <smartflow/detail/{header.name}>"]
    if code_lines(header.read_text(encoding="utf-8-sig")) != expected:
        errors.append(f"{header.relative_to(root)}: must only contain {' and '.join(expected)}")
    if header.name not in source_headers:
        errors.append(f"{header.relative_to(root)}: no {header.name} under src/ to forward to")
    if header.name not in registered:
        errors.append(f"{header.relative_to(root)}: CMakeLists.txt has no smartflow_public_header() for it")

if errors:
    print("\n".join(errors), file=sys.stderr)
    sys.exit(1)
print("Each source has its header next to it, and public headers forward to src/ declarations.")
