"""Run one trusted host-registered method in an isolated child process."""
import contextlib
import importlib.machinery
import importlib.util
import inspect
import json
import os
from pathlib import Path
import sys

STDERR_LIMIT = 4096  # bytes, as in pythonOperation.cpp, which leaves out a line that does not fit


class RegisteredSource(importlib.machinery.SourceFileLoader):
    """Load just the registered source afresh, even after a same-size edit within a second."""

    def find_spec(self, fullname, path, target=None):
        if fullname == self.name:
            return importlib.util.spec_from_file_location(fullname, self.path, loader=self)

    def get_code(self, fullname):
        return self.source_to_code(self.get_data(self.path), self.path)


def check_origin(name, module, expected):
    location = getattr(module, "__file__", None)
    if not location or Path(location).resolve() != expected:
        raise ImportError(f"Module {name} conflicts with the registered path {expected}.")


def load_module(filename):
    path = Path(filename).resolve()
    root = path.parent
    parts = [] if path.stem == "__init__" else [path.stem]
    # Import package modules by name so their relative imports keep working.
    while (root / "__init__.py").is_file() and root != root.parent:
        parts.insert(0, root.name)
        root = root.parent
    sys.path.insert(0, str(root))
    name = ".".join(parts) if root != path.parent else "smartflow_host_step"
    loader = RegisteredSource(name, str(path)) if path.suffix == ".py" else None
    if root != path.parent:
        if loader is None:
            return importlib.import_module(name)
        # A loaded parent from another installation would resolve relative imports there.
        for depth in range(1, len(parts)):
            parent = ".".join(parts[:depth])
            if parent in sys.modules:
                check_origin(parent, sys.modules[parent], root.joinpath(*parts[:depth], "__init__.py"))
        # The package initializer may import the step itself, before import_module returns.
        sys.meta_path.insert(0, loader)
        try:
            module = importlib.import_module(name)
        finally:
            sys.meta_path.remove(loader)
        check_origin(name, module, path)
        return module
    spec = importlib.util.spec_from_file_location(name, path, loader=loader)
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


class _FailureStderr:
    """Forward the default exception hook's writes and keep the end of its UTF-8 output."""

    def __init__(self, stream):
        self._stream = stream
        self._tail = b""

    def __getattr__(self, name):
        return getattr(self._stream, name)

    def write(self, text):
        written = self._stream.write(text)
        # The preceding byte tells whether the native worker's retained tail starts mid-line.
        limit = STDERR_LIMIT + 1
        encoded = text[-limit:].replace("\n", os.linesep).encode("utf-8", "backslashreplace")
        self._tail = (self._tail + encoded)[-limit:]
        return written

    def ends_with_omitted_line(self):
        if len(self._tail) <= STDERR_LIMIT or self._tail.startswith(b"\n"):
            return False
        return not self._tail.partition(b"\n")[2].strip()


def report_failure(kind, error, trace):
    """Print the traceback and add the origin if the native caller would omit the message."""
    stderr = _FailureStderr(sys.stderr)
    with contextlib.redirect_stderr(stderr):
        sys.__excepthook__(kind, error, trace)

    if trace is None or not stderr.ends_with_omitted_line():
        return
    while trace.tb_next is not None:
        trace = trace.tb_next
    sys.stderr.write(f"{kind.__name__} raised in {trace.tb_frame.f_code.co_filename}, line {trace.tb_lineno}. "
                     "Its message was left out because it is too long.\n")


if __name__ == "__main__":
    sys.excepthook = report_failure
    main()

