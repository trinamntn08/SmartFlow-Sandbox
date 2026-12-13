"""Stage the selected Windows CPython interpreter without its site packages."""
from pathlib import Path
import py_compile
import shutil
import sys
import tempfile
import zipfile


def stage(destination):
    root = Path(sys.base_prefix)
    dest = Path(destination)
    dest.mkdir(parents=True, exist_ok=True)
    tag = f"python{sys.version_info.major}{sys.version_info.minor}"
    for source in [root / "python.exe", root / (tag + ".dll"), root / "python3.dll",
                   root / "LICENSE.txt", *root.glob("vcruntime*.dll")]:
        if source.exists():
            shutil.copy2(source, dest)
    shutil.copytree(root / "DLLs", dest / "DLLs", dirs_exist_ok=True)
    lib = root / "Lib"
    with tempfile.TemporaryDirectory() as scratch, zipfile.ZipFile(
        dest / (tag + ".zip"), "w", zipfile.ZIP_DEFLATED
    ) as archive:
        bytecode = Path(scratch) / "module.pyc"
        for path in lib.rglob("*"):
            rel = path.relative_to(lib)
            if set(rel.parts).intersection({"site-packages", "__pycache__", "test", "tests", "idlelib", "tkinter", "turtledemo"}):
                continue
            if path.is_file() and path.suffix not in {".pyc", ".pyo"}:
                archive.write(path, rel)
                if path.suffix == ".py":
                    # zipimport looks beside the source. Both files ship in one immutable archive.
                    py_compile.compile(
                        str(path), cfile=str(bytecode), dfile=rel.as_posix(), doraise=True, optimize=0,
                        invalidation_mode=py_compile.PycInvalidationMode.UNCHECKED_HASH,
                    )
                    archive.write(bytecode, rel.with_suffix(".pyc"))
    (dest / (tag + "._pth")).write_text(f"{tag}.zip\nDLLs\n.\n", encoding="ascii")


if __name__ == "__main__":
    stage(sys.argv[1])

