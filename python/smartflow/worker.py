"""Run one trusted host-registered algorithm in an isolated child process."""
import contextlib
import importlib.util
import inspect
import json
from pathlib import Path
import sys


def load_module(filename):
    path = Path(filename).resolve()
    root = path.parent
    parts = [] if path.stem == "__init__" else [path.stem]
    # Import package modules by name so their relative imports keep working.
    while (root / "__init__.py").is_file() and root != root.parent:
        parts.insert(0, root.name)
        root = root.parent
    sys.path.insert(0, str(root))
    if root != path.parent:
        return importlib.import_module(".".join(parts))
    spec = importlib.util.spec_from_file_location("smartflow_host_step", filename)
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module


def main():
    filename, function = sys.argv[1:]
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
    from smartflow import Progress
    request = json.load(sys.stdin)
    protocol = sys.stdout

    def send(kind, value):
        print(json.dumps({kind: value}, allow_nan=False), file=protocol, flush=True)

    # Reserve stdout for the transport; host code's prints go to stderr.
    with contextlib.redirect_stdout(sys.stderr):
        module = load_module(filename)
        value = getattr(module, function)(request["inputs"], request["params"], request["context"])
        if inspect.isgenerator(value):
            # Generator yields are previews or progress; its return value is the settled result.
            generator = value
            while True:
                try:
                    item = next(generator)
                    send("progress" if isinstance(item, Progress) else "preview", item)
                except StopIteration as finished:
                    value = finished.value
                    break
    send("value", value)


if __name__ == "__main__":
    main()

