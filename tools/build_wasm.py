"""Build the portable engine with the pinned Zig distribution (pip install ziglang==0.14.1)."""
import argparse
import hashlib
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("output", type=Path)
parser.add_argument("--zig", default="zig")
args = parser.parse_args()
if subprocess.check_output([args.zig, "version"], text=True).strip() != "0.14.1":
    parser.error("Use Zig 0.14.1 for reproducible WebAssembly builds")
args.output.parent.mkdir(exist_ok=True, parents=True)
subprocess.run([
    args.zig, "c++", "-target", "wasm32-freestanding", "-std=c++17", "-Oz",
    "-fno-exceptions", "-fno-rtti", "-nostdlib", "-fno-stack-protector",
    "-Wl,--no-entry", "-Wl,--strip-all", str(root / "src/flow/execution/portableRun.cpp"),
    "-o", str(args.output),
], check=True)
print(hashlib.sha256(args.output.read_bytes()).hexdigest(), args.output)
