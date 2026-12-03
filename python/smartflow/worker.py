"""Run one trusted host-registered algorithm in an isolated child process."""
import contextlib
import importlib.util
import json
from pathlib import Path
import sys


def main():
    filename, function = sys.argv[1:]
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
    sys.path.insert(0, str(Path(filename).resolve().parent))
    spec = importlib.util.spec_from_file_location("smartflow_host_step", filename)
    module = importlib.util.module_from_spec(spec)
    request = json.load(sys.stdin)
    with contextlib.redirect_stdout(sys.stderr):
        spec.loader.exec_module(module)
        value = getattr(module, function)(request["inputs"], request["params"], request["context"])
    json.dump({"value": value}, sys.stdout, allow_nan=False)


if __name__ == "__main__":
    main()

