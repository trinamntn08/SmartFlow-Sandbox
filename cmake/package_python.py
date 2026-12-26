"""Stage the selected Windows CPython interpreter without its site packages."""
import importlib.util
import marshal
from pathlib import Path
import shutil
import sys
import tempfile
import zipfile


def bytecode(source, name):
    """Return the .pyc content for a module. Python loads it without comparing it with the source again.

    Compile in memory: replacing one temporary file for every module fails on Windows while another program,
    such as a virus scanner, still has that file open.
    """
    unchecked_hash = 1
    header = importlib.util.MAGIC_NUMBER + unchecked_hash.to_bytes(4, "little") + importlib.util.source_hash(source)
    return header + marshal.dumps(compile(source, name, "exec", dont_inherit=True, optimize=0))


def write_runtime(destination, tag):
    root = Path(sys.base_prefix)
    for name in ("python.exe", tag + ".dll", "python3.dll"):
        shutil.copy2(root / name, destination)
    for source in [root / "LICENSE.txt", *root.glob("vcruntime*.dll")]:
        if source.exists():
            shutil.copy2(source, destination)
    shutil.copytree(root / "DLLs", destination / "DLLs")
    lib = root / "Lib"
    archive_path = destination / (tag + ".zip")
    with zipfile.ZipFile(archive_path, "w", zipfile.ZIP_DEFLATED) as archive:
        for path in lib.rglob("*"):
            rel = path.relative_to(lib)
            if set(rel.parts).intersection({"site-packages", "__pycache__", "test", "tests", "idlelib", "tkinter", "turtledemo"}):
                continue
            if path.is_file() and path.suffix not in {".pyc", ".pyo"}:
                archive.write(path, rel)
                if path.suffix == ".py":
                    # zipimport looks beside the source. Both files ship in one immutable archive.
                    archive.writestr(rel.with_suffix(".pyc").as_posix(), bytecode(path.read_bytes(), rel.as_posix()))
    (destination / (tag + "._pth")).write_text(f"{tag}.zip\nDLLs\n.\n", encoding="ascii")
    with zipfile.ZipFile(archive_path) as archive:
        for name in ("encodings/__init__.py", "encodings/__init__.pyc"):
            archive.getinfo(name)


def stage(build_directory, generation):
    build = Path(build_directory).resolve(strict=True)
    parent = build / "libexec"
    parent.mkdir(exist_ok=True)
    destination = parent / "python"
    if parent.resolve() != parent or destination.resolve() != destination:
        raise ValueError("The private Python stage must be inside the build directory")
    if len(generation) != 64 or any(char not in "0123456789abcdef" for char in generation):
        raise ValueError("Invalid Python runtime generation")

    # Visual Studio can invoke the custom command again even with an up-to-date output.
    tag = f"python{sys.version_info.major}{sys.version_info.minor}"
    stamp = destination / ".stamp"
    latest_input = max(Path(__file__).stat().st_mtime_ns, Path(sys.executable).stat().st_mtime_ns)
    try:
        if (stamp.stat().st_mtime_ns >= latest_input and stamp.read_text(encoding="ascii").strip() == generation
                and (destination / "python.exe").is_file() and (destination / (tag + ".zip")).is_file()):
            return
    except (FileNotFoundError, UnicodeError):
        pass

    transaction = Path(tempfile.mkdtemp(prefix=f".python-{generation[:12]}-", dir=parent))
    candidate = transaction / "candidate"
    previous = transaction / "previous"
    try:
        candidate.mkdir()
        write_runtime(candidate, tag)
        (candidate / ".stamp").write_text(generation + "\n", encoding="ascii")
        if destination.exists():
            destination.rename(previous)
        try:
            candidate.rename(destination)
        except OSError:
            if previous.exists():
                previous.rename(destination)
            raise
    finally:
        # If restoring the previous stage failed, keep it available for recovery.
        if destination.exists() or not previous.exists():
            shutil.rmtree(transaction)


if __name__ == "__main__":
    stage(sys.argv[1], sys.argv[2])

