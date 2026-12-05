"""Check production C++ files have and include a matching declaration header."""

from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[1]
source = root / "src"
entry_points = {
    Path("app/desktop/main.cpp"),
    Path("app/runner/main.cpp"),
}
errors = []
for header in sorted(source.rglob("*.h")):
    if not re.fullmatch(r"[a-z][a-zA-Z0-9]*", header.stem):
        errors.append(f"{header.relative_to(source)}: filename must use lower camel case")
for cpp in sorted(source.rglob("*.cpp")):
    relative = cpp.relative_to(source)
    if relative in entry_points:
        continue
    if not re.fullmatch(r"[a-z][a-zA-Z0-9]*", cpp.stem):
        errors.append(f"{relative}: filename must use lower camel case")
    header = cpp.with_suffix(".h")
    if not header.is_file():
        errors.append(f"{relative}: missing {header.name}")
        continue
    header_text = header.read_text(encoding="utf-8-sig")
    without_comments = re.sub(r"/\*.*?\*/|//[^\n]*", "", header_text, flags=re.S)
    declarations = [line for line in without_comments.splitlines() if line.strip() and not line.lstrip().startswith("#")]
    if not declarations:
        errors.append(f"{header.relative_to(source)}: declare this module's types or functions here")
    first_line = cpp.read_text(encoding="utf-8-sig").splitlines()[0:1]
    if first_line != [f'#include "{header.name}"']:
        errors.append(f'{relative}: first line must be #include "{header.name}"')

if errors:
    print("\n".join(errors), file=sys.stderr)
    sys.exit(1)
print("Production C++ files include their matching declaration headers first.")
