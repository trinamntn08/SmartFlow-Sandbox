"""Exercise the installed Python package, native executable, and worker boundary."""
import base64
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import unittest
import zlib

if __name__ == "__main__":
    prefix = Path(sys.argv.pop(1)).resolve()
    executable = None
    if "--runner" in sys.argv:
        index = sys.argv.index("--runner")
        executable = sys.argv[index+1]
        del sys.argv[index:index+2]
    sys.path.insert(0, str(prefix / "python"))
    from smartflow import Registry, instance


def paced(inputs, params, context):
    from smartflow import Progress  # the worker imports this module without running its main block
    yield Progress(0.25)
    yield "halfway"
    time.sleep(0.4)
    return params["value"]


def plus(inputs, params, context):
    assert context["label"] == "Échelle 数値"
    return inputs["x"] + params["delta"]


def interpreter_path(inputs, params, context):
    return sys.executable


def isolated_step(inputs, params, context):
    if context.get("crash"):
        os._exit(23)
    if context.get("exit_without_value"):
        os._exit(0)
    if context.get("long_line_exit"):
        print("password=" + "x" * 8192 + "private-value", file=sys.stderr)
        os._exit(1)
    if context.get("noisy_failure"):
        print("discarded prefix", file=sys.stderr)
        print("数" * 32768, file=sys.stderr)
        raise RuntimeError("Final traceback: Échelle 数値")
    fresh = not hasattr(sys, "smartflow_step_ran")
    sys.smartflow_step_ran = True
    return fresh


def chained_failure(inputs, params, context):
    cause = None
    for _ in range(params["causes"]):
        try:
            raise ValueError("step") from cause
        except ValueError as error:
            cause = error
    raise RuntimeError(params["message"]) from cause


class UnprintableError(Exception):
    def __str__(self):
        raise ValueError("no text")


class StatefulError(Exception):
    def __str__(self):
        if getattr(self, "rendered", False):
            print("exception formatted twice", file=sys.stderr)
            return "second message"
        self.rendered = True
        return super().__str__()


def failure(inputs, params, context):
    if context.get("default_hook"):
        sys.excepthook = sys.__excepthook__
    message = params["message"].replace("<surrogate>", "\ud800")  # which UTF-8 input cannot hold
    if params["error"] == "source":
        compile("value = = " + message, "source.py", "exec")
    errors = (RuntimeError, SyntaxError, SystemExit, KeyboardInterrupt, UnprintableError, StatefulError)
    raise {error.__name__: error for error in errors}[params["error"]](message)


def stream_labels(inputs, params, context):
    from smartflow import Progress
    yield Progress(0.25)
    yield context["label"]
    yield Progress(0.75)
    yield context["label"] + "!"
    return context["label"] + "!!"


def optional_plus(inputs, params, context):
    return inputs.get("x", 0) + params["delta"]


def invalid_number(inputs, params, context):
    return "seven"


def multi_output(inputs, params, context):
    return context["outputs"]


def grayscale_image(width, height, pixel):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    rows = (b"\0" + bytes(pixel(x, y) for x in range(width)) for y in range(height))
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">2I5B", width, height, 8, 0, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(b"".join(rows))) + chunk(b"IEND", b""))
    return {"format": "png", "width": width, "height": height, "data": base64.b64encode(png).decode("ascii")}


class PythonHostTests(unittest.TestCase):
    def setUp(self):
        self.graph = json.loads((prefix / "examples/number.graph.json").read_text())
        self.registry = Registry(executable)

    def test_demo_interpreter(self):
        result = self.registry.run(self.graph)
        self.assertEqual(result["outputs"], {"source": 7, "scale": 21}, result)

    @unittest.skipUnless(os.name == "nt", "Windows ships a private Python standard library")
    def test_bundled_bytecode_keeps_source(self):
        python = prefix / "libexec/python/python.exe"
        probe = ("import inspect, json, sys; "
                 "print(json.dumps([json.__file__, inspect.getsource(json.dumps), "
                 "f'python{sys.version_info.major}{sys.version_info.minor}']))")
        path, source, tag = json.loads(subprocess.check_output([python, "-I", "-c", probe]))
        self.assertTrue(path.replace("\\", "/").endswith(".zip/json/__init__.pyc"), path)
        self.assertIn("def dumps(", source)
        versioned = {file.name for file in python.parent.glob("python*")
                     if file.suffix in {".dll", ".zip", "._pth"} and file.name != "python3.dll"}
        self.assertEqual(versioned, {f"{tag}.dll", f"{tag}.zip", f"{tag}._pth"})
        self.assertEqual((python.parent / f"{tag}._pth").read_text().splitlines(), [f"{tag}.zip", "DLLs", "."])

    def start_worker(self, module, function, params, context):
        request = {"inputs": {}, "params": params, "context": context}
        worker = (prefix / "python/smartflow/worker.py").as_posix()  # as the runner writes it
        command = [sys.executable, "-I", "-X", "utf8", "-u", worker, module, function]
        return subprocess.run(command, input=json.dumps(request, ensure_ascii=False).encode(), capture_output=True,
                              timeout=20)

    def run_worker(self, module, function, context):
        process = self.start_worker(module, function, {}, context)
        self.assertEqual(process.returncode, 0, process.stderr.decode(errors="replace"))
        return [json.loads(line) for line in process.stdout.splitlines()]

    def test_worker_event_order(self):
        label = "Échelle 数値"
        events = self.run_worker(__file__, "stream_labels", {"label": label})
        self.assertEqual(events, [{"progress": 0.25}, {"preview": label}, {"progress": 0.75},
                                  {"preview": label + "!"}, {"value": label + "!!"}])

    def test_worker_respects_registered_path(self):
        import tempfile
        from types import ModuleType
        from unittest.mock import patch
        from smartflow import worker

        with patch.object(sys, "path", sys.path.copy()), patch.dict(sys.modules, smartflow_host_step=ModuleType("old")):
            with self.subTest("standalone"):
                step = worker.load_module(prefix / "examples/scale.py")
                self.assertEqual(step.scale({"number": 7}, {"factor": 3}, {}), 21)
            with tempfile.TemporaryDirectory() as directory:
                package = Path(directory) / "smartflow"
                package.mkdir()
                for path in (package / "__init__.py", package / "other.py"):
                    path.touch()
                    with self.subTest(path=path), self.assertRaisesRegex(ImportError, "smartflow"):
                        worker.load_module(path)

    def test_worker_reloads_edited_source(self):
        import py_compile
        import tempfile

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            package = root / "steps"
            package.mkdir()
            (package / "__init__.py").write_text("from .step import step\n")
            (package / "helper.py").write_text("base = 10\n")
            for path in (root / "step.py", package / "step.py", package / "__init__.py"):
                with self.subTest(path=path):
                    prelude = "from .helper import base\n" if path.parent == package else "base = 10\n"
                    code = prelude + "def step(inputs, params, context): return base + "
                    path.write_text(code + "1\n")
                    stamp = path.stat().st_mtime_ns
                    py_compile.compile(str(path), doraise=True,
                                       invalidation_mode=py_compile.PycInvalidationMode.TIMESTAMP)
                    path.write_text(code + "2\n")
                    os.utime(path, ns=(stamp, stamp))
                    self.assertEqual(self.run_worker(path, "step", {}), [{"value": 12}])

    def test_crashed_worker_and_fresh_invocations(self):
        step_type = {"id": "test.isolated", "version": 1}
        method = {"id": "python", "version": 1}
        step = dict(step_type, outputs=[{"name": "value", "type": "test.flag@1"}])
        self.registry.register(step, [(dict(method, execution={"reentrant": True}), isolated_step)])
        node = {"id": "first", "stepType": step_type, "algorithm": method, "params": {}}
        graph = {"schemaVersion": 2, "id": "isolation", "nodes": [node], "edges": []}
        graph["nodes"].append(dict(node, id="second"))
        for parallel in (False, True):
            with self.subTest(parallel=parallel):
                failed = self.registry.run(graph, {"crash": True}, parallel=parallel)
                self.assertEqual((failed["phase"], failed["nodes"]["first"]["status"], failed["outputs"]),
                                 ("failed", "failed", {}))
                reason = failed["nodes"]["first"]["reason"]
                self.assertIn("exit code 23", reason)
                self.assertIn(f"first: {reason}", failed["diagnostics"])

                long_line = self.registry.run(graph, {"long_line_exit": True}, parallel=parallel)
                self.assertEqual(long_line["nodes"]["first"]["reason"],
                                 "Python worker error line omitted (exceeds 4096 bytes).")

                incomplete = self.registry.run(graph, {"exit_without_value": True}, parallel=parallel)
                self.assertEqual(incomplete["nodes"]["first"]["reason"],
                                 "Python worker returned an invalid response.")

                noisy = self.registry.run(graph, {"noisy_failure": True}, parallel=parallel)
                reason = noisy["nodes"]["first"]["reason"]
                self.assertIn("RuntimeError: Final traceback: Échelle 数値", reason)
                self.assertNotIn("discarded prefix", reason)
                self.assertNotIn("\ufffd", reason)
                self.assertLessEqual(len(reason.encode("utf-8")), 4096)
                self.assertEqual(noisy["outputs"], {})

                result = self.registry.run(graph, parallel=parallel)
                self.assertEqual(result["outputs"], {"first": True, "second": True}, result)

    def test_failure_that_fits_keeps_its_traceback(self):
        def run(error, message, **context):
            process = self.start_worker(__file__, "failure", {"error": error, "message": message}, context)
            return process.returncode, process.stdout, process.stderr

        fits = 4096 - len("RuntimeError: ") - len(os.linesep)
        cases = {"longest": ("RuntimeError", "é" * (fits // 2)), "surrogate": ("RuntimeError", "<surrogate>"),
                 "short-last-line": ("RuntimeError", "x" * 5000 + "\nend"),
                 "unprintable": ("UnprintableError", "x" * 5000), "source": ("source", "x" * 5000),
                 "exit": ("SystemExit", "x" * 5000)}
        cases.update({error: (error, "short") for error in ("RuntimeError", "SyntaxError", "KeyboardInterrupt")})
        for name, (error, message) in cases.items():
            with self.subTest(name):
                self.assertEqual(run(error, message), run(error, message, default_hook=True))
        with self.subTest("chained"):
            stderr = self.start_worker(__file__, "chained_failure", {"causes": 3, "message": "end"}, {}).stderr
            self.assertTrue(stderr.endswith(b"RuntimeError: end" + os.linesep.encode()), stderr)

    def test_long_message_is_replaced_by_its_origin(self):
        fits = 4096 - len("RuntimeError: ") - len(os.linesep)
        cases = {"one-byte-more": "x" * (fits + 1), "two-byte-characters": "é" * (fits // 2 + 1),
                 "escaped": "<surrogate>" * 1000, "last-of-several": "start\n" + "x" * 5000,
                 "blank-lines-after": "x" * 5000 + "\n \n", "line-breaks-after": "x" * (fits - 10) + "\n" * 20}
        for name, message in cases.items():
            with self.subTest(name):
                params = {"error": "RuntimeError", "message": message}
                default = self.start_worker(__file__, "failure", params, {"default_hook": True})
                process = self.start_worker(__file__, "failure", params, {})
                self.assertEqual((process.returncode, process.stdout), (1, b""))
                self.assertTrue(process.stderr.startswith(default.stderr))
                file, line = re.findall(r'File "(.+)", line (\d+), in failure', default.stderr.decode())[-1]
                self.assertEqual(process.stderr[len(default.stderr):].decode(),
                                 f"RuntimeError raised in {file}, line {line}. "
                                 f"Its message was left out because it is too long.{os.linesep}")

    def test_long_stateful_error_uses_the_emitted_message(self):
        params = {"error": "StatefulError", "message": "x" * 5000}
        default = self.start_worker(__file__, "failure", params, {"default_hook": True})
        process = self.start_worker(__file__, "failure", params, {})
        self.assertEqual((process.returncode, process.stdout), (1, b""))
        self.assertTrue(process.stderr.startswith(default.stderr))
        file, line = re.findall(r'File "(.+)", line (\d+), in failure', default.stderr.decode())[-1]
        self.assertEqual(process.stderr[len(default.stderr):].decode(),
                         f"StatefulError raised in {file}, line {line}. "
                         f"Its message was left out because it is too long.{os.linesep}")

    def test_long_failure_starts_with_a_complete_line(self):
        before_message = {}
        for causes in (1, 40):
            process = self.start_worker(__file__, "chained_failure", {"causes": causes, "message": "x"}, {})
            before_message[causes] = process.stderr.decode().rstrip()[:-1]
        limit = 4096 - len(os.linesep)  # without the last line break, which is not reported
        longest = "x" * (limit - len(before_message[1].encode()))
        clipped = {"one-byte-more": (1, longest + "x")}
        clipped.update({f"message-{length}": (40, "x" * length) for length in (10, 60, 110, 160)})
        # A partial line can lose the password label before redaction sees it.
        cases = {"fits": (1, longest), "single-line": (0, "password=" + "\U0001F600" * limit + "private-value"),
                 **clipped}

        step_type = {"id": "test.failure", "version": 1}
        method = {"id": "python", "version": 1}
        step = dict(step_type, outputs=[{"name": "value", "type": "test.flag@1"}])
        self.registry.register(step, [(dict(method, execution={"reentrant": True}), chained_failure)])
        nodes = [{"id": name, "stepType": step_type, "algorithm": method,
                  "params": {"causes": causes, "message": message}} for name, (causes, message) in cases.items()]
        graph = {"schemaVersion": 2, "id": "failure", "nodes": nodes, "edges": []}
        report = self.registry.run(graph, parallel=True)["nodes"]

        self.assertEqual(report["fits"]["reason"], before_message[1] + longest)
        with self.subTest("single-line"):
            reason = report["single-line"]["reason"]
            self.assertRegex(reason, r"^RuntimeError raised in .*test_python_host\.py, line \d+\. "
                                     r"Its message was left out because it is too long\.$")
            self.assertNotIn("password=", reason)
            self.assertNotIn("private-value", reason)
        # Part of a line could be half a path, in which nobody recognizes the home folder any more.
        for name, (causes, message) in clipped.items():
            with self.subTest(name):
                reported = [line.strip() for line in report[name]["reason"].splitlines()]
                expected = [line.strip() for line in (before_message[causes] + message).splitlines()]
                self.assertGreater(len(reported), 1)
                self.assertEqual(reported, expected[-len(reported):])
                self.assertLessEqual(len(report[name]["reason"].encode()), limit)

    def test_trusted_registration_uses_requested_or_default_interpreter(self):
        step_type = {"id": "test.interpreter", "version": 1}
        step = dict(step_type, outputs=[{"name": "path", "type": "test.path@1"}])
        method = {"id": "python", "version": 1}
        self.registry.register(step, [(method, interpreter_path)])
        graph = {"schemaVersion": 2, "id": "interpreter", "edges": [],
                 "nodes": [{"id": "probe", "stepType": step_type, "algorithm": method, "params": {}}]}

        hosted = self.registry.run(graph)
        self.assertEqual(hosted["phase"], "complete", hosted)
        self.assertEqual(Path(hosted["outputs"]["probe"]).resolve(), Path(sys.executable).resolve(), hosted)

        # A direct runner request can omit the interpreter while still supplying trusted steps.
        request = {"graph": graph, "steps": self.registry.steps}
        process = subprocess.run([self.registry.executable], input=json.dumps(request).encode(), capture_output=True)
        self.assertEqual(process.returncode, 0, process.stderr.decode(errors="replace"))
        default = json.loads(process.stdout)
        self.assertEqual(default["phase"], "complete", default)
        if os.name == "nt":
            expected = prefix / "libexec/python/python.exe"
        elif executable is not None:
            expected = Path(sys.executable)
        else:
            system_python = shutil.which("python3")
            self.assertIsNotNone(system_python, "Linux installations need python3 on PATH.")
            expected = Path(system_python)
        self.assertEqual(Path(default["outputs"]["probe"]).resolve(), expected.resolve(), default)

        if sys.platform == "linux" and executable is None:
            with tempfile.TemporaryDirectory() as empty_path:
                process = subprocess.run(
                    [self.registry.executable], input=json.dumps(request).encode(), capture_output=True,
                    env=dict(os.environ, PATH=empty_path), check=True, timeout=20,
                )
            unavailable = json.loads(process.stdout)
            self.assertEqual(unavailable["phase"], "failed", unavailable)
            self.assertIn("Could not start Python interpreter 'python3'", unavailable["nodes"]["probe"]["reason"])

    def test_host_callable(self):
        step = {"id": "test.add", "version": 1, "title": "Add delta",
                "inputs": [{"name": "x", "type": "number@1"}], "outputs": [{"name": "sum", "type": "number@1"}]}
        method = {"id": "python", "version": 1, "parameters": [{"name": "delta", "default": 4}]}
        self.registry.register(step, [(method, plus)])
        node = self.graph["nodes"][1]
        node.update(stepType={"id": "test.add", "version": 1}, algorithm={"id": "python", "version": 1}, params={})
        self.graph["edges"][0]["to"]["port"] = "x"
        report = self.registry.run(self.graph, context={"number": 20, "label": "Échelle 数値"})
        self.assertEqual(report["outputs"]["scale"], 24, report)

    def test_malformed_registrations_are_refused(self):
        port = {"name": "x", "type": "number@1"}
        method = {"id": "python"}
        invalid_versions = ("2", 1.5, True, None, 2**63, 10**30)
        cases = (
            ({"id": "test.bad", "input": [port]}, method, "Step test.bad has an unknown key input."),
            ({"id": "test.bad", "inputs": {"x": "number@1"}}, method, "Step test.bad needs a list of inputs."),
            ({"id": "test.bad", "inputs": [{"name": "x"}]}, method, "A port of Step test.bad needs type."),
            ({"id": "test.bad", "inputs": [port, port]}, method, "test.bad@1 input x is declared twice."),
            ({"id": "test.bad"}, {"id": "python", "parameters": [{"name": "delta"}]},
             "A parameter of Step test.bad method python needs default."),
            ({"id": "test.bad"}, dict(method, parameters=[{"name": "delta", "default": 1, "min": "5"}]),
             "A parameter of Step test.bad method python needs a number for min."),
            ({"id": "test.bad"}, dict(method, parameters=[{"name": "delta", "default": 1, "max": "5"}]),
             "A parameter of Step test.bad method python needs a number for max."),
            ({"id": "test.bad"}, dict(method, execution="reentrant"),
             "Step test.bad method python needs an object for execution."),
            ({"id": "test.bad"}, dict(method, execution={"reentrant": "yes"}),
             "The execution of Step test.bad method python needs true or false for reentrant."),
            ({"id": "test.bad"}, dict(method, execution={"threadLimit": 2.5}),
             "The execution of Step test.bad method python needs a whole number for threadLimit."),
            ({"id": "test.bad"}, dict(method, execution={"threadLimit": "2"}),
             "The execution of Step test.bad method python needs a whole number for threadLimit."),
            ({"id": "test.bad"}, dict(method, execution={"reentrant": True, "exclusive": "camera"}),
             "The execution of Step test.bad method python needs a list of exclusive."),
            ({"id": "test.bad"}, dict(method, execution={"reentrant": True, "exclusive": ["camera", 1]}),
             "The execution of Step test.bad method python needs text for each name in exclusive."),
            ({"id": 5}, method, "A step needs text for id."),
            ({"id": "test.bad", "title": 5}, method, "Step test.bad needs text for title."),
            ({"id": "test.bad", "title": None}, method, "Step test.bad needs text for title."),
            ({"id": "test.bad", "inputs": [dict(port, name=5)]}, method,
             "A port of Step test.bad needs text for name."),
            ({"id": "test.bad", "inputs": [dict(port, name="")]}, method, "test.bad@1 input needs a name."),
            ({"id": "test.bad", "outputs": [dict(port, type=5)]}, method,
             "A port of Step test.bad needs text for type."),
            ({"id": "test.bad", "inputs": [dict(port, optional="yes")]}, method,
             "A port of Step test.bad needs true or false for optional."),
            ({"id": "test.bad"}, {"id": 5}, "A method of Step test.bad needs text for id."),
            ({"id": "test.bad"}, dict(method, title=5), "Step test.bad method python needs text for title."),
            ({"id": "test.bad"}, dict(method, parameters=[{"name": 5, "default": 1}]),
             "A parameter of Step test.bad method python needs text for name."),
            ({"id": "test.bad"}, dict(method, parameters=[{"name": "delta", "default": 1, "label": 5}]),
             "A parameter of Step test.bad method python needs text for label."),
            *(({"id": "test.bad", "version": version}, method, "Step test.bad needs a whole number for version.")
              for version in invalid_versions),
            *(({"id": "test.bad"}, dict(method, version=version),
               "Step test.bad method python needs a whole number for version.") for version in invalid_versions),
            ({"id": "test.bad", "version": 0}, method, "Step type test.bad@0 needs a version of 1 or higher."),
        )
        for step, declared, message in cases:
            with self.subTest(message=message, step=step, method=declared):
                registry = Registry(executable)
                registry.register(step, [(declared, plus)])
                with self.assertRaisesRegex(RuntimeError, re.escape(message)):
                    registry.run(self.graph)

    def test_empty_texts_and_any_64_bit_version_are_accepted(self):
        for version in (2.0, 2**63 - 1):
            with self.subTest(version=version):
                registry = Registry(executable)
                step = {"id": "test.good", "version": version, "title": "", "outputs": [{"name": "sum", "type": ""}]}
                method = {"id": "python", "version": version, "title": "",
                          "parameters": [{"name": "delta", "label": "", "default": 1}]}
                registry.register(step, [(method, optional_plus)])
                node = {"id": "good", "stepType": {"id": "test.good", "version": version},
                        "algorithm": {"id": "python", "version": version}, "params": {}}
                run = registry.run({"schemaVersion": 2, "id": "good", "nodes": [node], "edges": []})
                self.assertEqual((run["phase"], run["outputs"]), ("complete", {"good": 1}), run)

    def test_methods_need_a_module_and_a_function(self):
        entry = {"method": {"id": "python"}, "module": __file__, "function": "plus"}

        def register(methods):
            request = {"graph": self.graph, "steps": [{"step": {"id": "test.bad"}, "methods": methods}]}
            return subprocess.run([self.registry.executable], input=json.dumps(request).encode(),
                                  capture_output=True, timeout=20)

        accepted = register([entry])
        self.assertEqual((accepted.returncode, accepted.stderr), (0, b""), accepted)
        for key in ("module", "function"):
            message = f"Step test.bad method python needs text for {key}."
            absent = {name: value for name, value in entry.items() if name != key}
            for invalid in (absent, *(dict(entry, **{key: value}) for value in ("", None, 1, [entry[key]]))):
                with self.subTest(key=key, value=invalid.get(key, "absent")):
                    # The graph does not use the step, so only its registration can fail.
                    result = register([dict(entry, method={"id": "other"}), invalid])
                    self.assertEqual((result.returncode, result.stdout), (2, b""), result)
                    self.assertEqual(result.stderr.decode().strip(), message)

    def test_optional_input_and_versioned_parameter_bounds(self):
        step = {"id": "test.optional-add", "inputs": [{"name": "x", "type": "number@1", "optional": True}],
                "outputs": [{"name": "sum", "type": "number@1"}]}
        methods = [
            {"id": "python", "version": version,
             "parameters": [{"name": "delta", "default": default, "min": -1, "max": 4}]}
            for version, default in ((1, 2), (2, 4))
        ]
        self.registry.register(step, [(method, optional_plus) for method in methods])
        node = self.graph["nodes"][1]
        node.update(stepType={"id": "test.optional-add", "version": 1}, algorithm={"id": "python", "version": 1},
                    params={})
        self.graph["edges"][0]["to"]["port"] = "x"
        wired = self.registry.run(self.graph)
        self.assertEqual((wired["phase"], wired["outputs"]["scale"], wired["values"]["scale"]),
                         ("complete", 9, {"sum": 9}))

        self.graph["edges"].clear()
        node["algorithm"]["version"] = 2
        omitted = self.registry.run(self.graph, parallel=True, threads=2)
        self.assertEqual((omitted["phase"], omitted["outputs"]["scale"]), ("complete", 4))
        node["params"]["delta"] = -1
        minimum = self.registry.run(self.graph)
        self.assertEqual((minimum["phase"], minimum["outputs"]["scale"]), ("complete", -1))

        for value in (-2, 5, "4"):
            with self.subTest(value=value):
                node["params"]["delta"] = value
                invalid = self.registry.run(self.graph)
                self.assertEqual((invalid["phase"], invalid["outputs"]), ("failed", {}))
                self.assertIn("scale: invalid delta.", invalid["diagnostics"])

    def test_invalid_numeric_output(self):
        step = {"id": "test.invalid-number", "outputs": [{"name": "number", "type": "number@1"}]}
        method = {"id": "python", "version": 1}
        self.registry.register(step, [(method, invalid_number)])
        source, scale = self.graph["nodes"]
        self.graph["nodes"].append(dict(source, id="independent"))
        source.update(stepType={"id": "test.invalid-number", "version": 1}, algorithm=method, params={})
        scale["algorithm"]["id"] = "multiply-native"

        for parallel in (False, True):
            with self.subTest(parallel=parallel):
                run = self.registry.run(self.graph, parallel=parallel, threads=2 if parallel else 1)
                self.assertEqual((run["phase"], run["outputs"]), ("failed", {"independent": 7}))
                self.assertEqual(run["values"], {"independent": {"number": 7}})
                self.assertEqual((run["completed"], run["total"]), (1, 3))
                self.assertEqual(run["nodes"]["source"]["status"], "failed")
                self.assertEqual(run["nodes"]["scale"]["status"], "skipped")
                self.assertEqual(run["nodes"]["independent"]["status"], "complete")
                self.assertIn("source: Output number: Expected a finite number.", run["diagnostics"])

    def test_numeric_and_image_output_validation(self):
        outputs = (("image", "image@1"), ("number", "number@1"), ("opaque", "host.opaque@2"))
        step = {"id": "test.multi-output", "outputs": [{"name": name, "type": kind} for name, kind in outputs]}
        method = {"id": "python", "version": 1}
        self.registry.register(step, [(method, multi_output)])
        source, scale = self.graph["nodes"]
        source.update(stepType={"id": "test.multi-output", "version": 1}, algorithm=method, params={})
        scale["algorithm"]["id"] = "multiply-native"

        image = grayscale_image(3, 2, lambda x, y: x + y)
        values = {"image": image, "number": 7, "opaque": {"host-value": [1, "two"]}}
        valid = self.registry.run(self.graph, context={"outputs": values})
        self.assertEqual((valid["phase"], valid["values"]["source"], valid["outputs"]["scale"]),
                         ("complete", values, 21))

        for port, value, reason in (("image", dict(image, width=4), "Invalid PNG data or image dimensions."),
                                    ("number", True, "Expected a finite number.")):
            with self.subTest(port=port):
                run = self.registry.run(self.graph, context={"outputs": dict(values, **{port: value})})
                self.assertEqual((run["phase"], run["outputs"], run["values"]), ("failed", {}, {}))
                self.assertEqual(run["nodes"]["source"]["status"], "failed")
                self.assertEqual(run["nodes"]["scale"]["status"], "skipped")
                self.assertIn(f"source: Output {port}: {reason}", run["diagnostics"])

    def test_runner_request_envelope(self):
        project = json.loads((prefix / "examples/number.project.json").read_text())

        def direct(request):
            payload = request if isinstance(request, bytes) else json.dumps(request).encode("utf-8")
            return subprocess.run([self.registry.executable], input=payload, capture_output=True, timeout=20)

        malformed = (
            (b"{", b"Invalid request JSON"),
            ([], b"JSON object"),
            ({}, b"exactly one graph or project"),
            ({"graph": self.graph, "project": project}, b"exactly one graph or project"),
            ({"graph": []}, b"exactly one graph or project"),
            ({"project": ""}, b"exactly one graph or project"),
            ({"graph": self.graph, "options": []}, b"options must be an object"),
            ({"graph": self.graph, "steps": {}}, b"steps must be an array"),
            ({"graph": self.graph, "context": True}, b"context must be an object"),
            ({"graph": self.graph, "options": {"mode": "parallel", "threads": 65}}, b"1 to 64 threads."),
            ({"graph": self.graph, "interpreter": 1}, b"interpreter must be a nonempty string"),
            ({"graph": self.graph, "graphId": "number-scale"}, b"graphId must be"),
            ({"project": project, "graphId": False}, b"graphId must be"),
        )
        for request, message in malformed:
            with self.subTest(message=message):
                result = direct(request)
                self.assertEqual((result.returncode, result.stdout), (2, b""), result)
                self.assertIn(message, result.stderr)

        result = direct({"graph": self.graph, "steps": [], "context": {"label": "Échelle 数値"}})
        self.assertEqual((result.returncode, result.stderr), (0, b""), result)
        self.assertEqual(json.loads(result.stdout)["outputs"]["scale"], 21)
        self.graph["nodes"][0]["stepType"]["id"] = "missing.step-type"
        result = direct({"graph": self.graph})
        self.assertEqual((result.returncode, result.stderr), (0, b""), result)
        self.assertEqual(json.loads(result.stdout)["phase"], "failed")

    def test_project_graph(self):
        project = json.loads((prefix / "examples/number.project.json").read_text())
        self.assertEqual(self.registry.run(project)["outputs"], {"source": 7, "scale": 21})
        second = json.loads(json.dumps(self.graph))
        second["id"] = "native"
        second["nodes"][0]["params"]["value"] = 5
        second["nodes"][1]["algorithm"]["id"] = "multiply-native"
        project["graphs"].append(second)
        self.assertEqual(self.registry.run(project, graph_id="native")["outputs"], {"source": 5, "scale": 15})
        self.assertEqual(self.registry.run(graph=project, graph_id="native")["outputs"]["scale"], 15)
        for missing in ("missing", ""):
            with self.assertRaises(RuntimeError):
                self.registry.run(project, graph_id=missing)
        with self.assertRaises(ValueError):
            self.registry.run(self.graph, graph_id="native")

    def test_component_instance(self):
        project = json.loads((prefix / "examples/component.project.json").read_text())
        component = json.loads((prefix / "examples/scale-twice.component.json").read_text())
        self.assertEqual(project["components"], [component])
        embedded = instance(component, "tool", {"second-factor": 2})
        embedded.pop("component")
        self.assertEqual(project["graphs"][0]["nodes"][1], embedded)
        run = self.registry.run(project)
        self.assertEqual(run["outputs"], {"source": 7, "tool.first": 21, "tool.second": 42, "tool": 42}, run)
        self.assertEqual(run["values"]["tool"], {"number": 42})
        self.assertEqual(run["nodes"]["tool"]["status"], "complete")
        self.assertEqual(run["scopes"]["tool.second"], {"instance": "tool", "node": "second"})
        self.assertEqual((run["completed"], run["total"]), (3, 3))
        graph = project["graphs"][0]
        graph["nodes"][1] = instance(component, "tool", {"first-factor": 1, "second-factor": 4})
        self.assertEqual(self.registry.run(graph, parallel=True)["outputs"]["tool"], 28)
        graph["nodes"][1]["params"]["second-factor"] = "four"
        invalid = self.registry.run(graph)
        self.assertIn("tool: invalid second-factor.", invalid["diagnostics"])
        self.assertEqual((invalid["phase"], invalid["outputs"]), ("failed", {}))

    def test_graph_with_shared_component_definition(self):
        project = json.loads((prefix / "examples/component.project.json").read_text())
        graph = dict(project["graphs"][0], components=project["components"])
        report = self.registry.run(graph)
        self.assertEqual((report["phase"], report["outputs"]["tool"]), ("complete", 42), report)
        self.assertEqual(report["values"]["tool"], {"number": 42})
        self.assertEqual(report["scopes"]["tool.second"], {"instance": "tool", "node": "second"})
        graph.pop("components")
        failed = self.registry.run(graph)
        self.assertEqual(failed["phase"], "failed")
        self.assertIn("tool: missing component scale-twice@1", failed["diagnostics"])

    def test_component_instance_owns_definition_and_params(self):
        from collections import UserDict

        definition = json.loads((prefix / "examples/scale-twice.component.json").read_text())
        params = UserDict({"second-factor": 2, "annotation": {"choices": ["original"]}})
        retained = instance(definition, "tool", params)
        sibling = instance(definition, "other", params)
        definition["version"] = 2
        definition["graph"]["nodes"][0]["params"]["factor"] = 9
        params["annotation"]["choices"].append("source edit")
        self.assertEqual(retained["algorithm"]["version"], 1)
        self.assertEqual(retained["component"]["version"], 1)
        sibling["component"]["graph"]["nodes"][0]["params"]["factor"] = 11
        sibling["params"]["annotation"]["choices"].append("sibling edit")
        self.assertEqual(retained["component"]["graph"]["nodes"][0]["params"]["factor"], 3)
        self.assertEqual(retained["params"]["annotation"]["choices"], ["original"])

        project = json.loads((prefix / "examples/component.project.json").read_text())
        graph = project["graphs"][0]
        graph["nodes"][1] = retained
        run = self.registry.run(graph)
        self.assertEqual(run["outputs"], {"source": 7, "tool.first": 21, "tool.second": 42, "tool": 42}, run)
        retained["params"]["annotation"]["choices"].append(float("nan"))
        with self.assertRaises(ValueError):
            self.registry.run(graph)

    def test_image_contour_demo(self):
        graph = json.loads((prefix / "examples/image-contours.graph.json").read_text(encoding="utf-8"))
        run = self.registry.run(graph, parallel=True, threads=2)
        self.assertEqual((run["phase"], run["completed"], run["total"]), ("complete", 5, 5), run["diagnostics"])
        images = run["outputs"]
        self.assertEqual(set(images), {"source", "grayscale", "blur", "threshold", "contours"})
        self.assertEqual(run["values"]["contours"], {"image": images["contours"], "objects": 3})
        self.assertEqual(len({image["data"] for image in images.values()}), len(images))
        for image in images.values():
            self.assertEqual((image["format"], image["width"], image["height"]), ("png", 768, 480))
            png = base64.b64decode(image["data"], validate=True)
            self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
            self.assertEqual(struct.unpack_from(">II", png, 16), (768, 480))

    def test_image_input_and_minimum_area(self):
        graph = json.loads((prefix / "examples/image-contours.graph.json").read_text(encoding="utf-8"))
        nodes = {node["id"]: node for node in graph["nodes"]}
        nodes["blur"]["params"]["radius"] = 0
        contour_params = nodes["contours"]["params"]
        image = grayscale_image(20, 12, lambda x, y: 255 if (
            1 <= x <= 5 and 1 <= y <= 5 or 14 <= x <= 15 and 8 <= y <= 9) else 0)
        context = {"image": image}
        for minimum_area, expected in ((1, 2), (5, 1), (26, 0)):
            with self.subTest(minimum_area=minimum_area):
                contour_params["minimum-area"] = minimum_area
                run = self.registry.run(graph, context)
                self.assertEqual(run["phase"], "complete", run["diagnostics"])
                self.assertEqual(run["outputs"]["source"], image)
                self.assertEqual(run["values"]["contours"]["objects"], expected)
                overlay = run["outputs"]["contours"]
                self.assertEqual((overlay["width"], overlay["height"]), (20, 12))
        run = self.registry.run(graph, {"image": dict(image, width=19)})
        self.assertEqual(run["phase"], "failed")
        self.assertEqual(run["nodes"]["source"]["status"], "failed")
        self.assertEqual(run["nodes"]["contours"]["status"], "skipped")

    def test_existing_image_step_type_registration(self):
        step = {"id": "image.blur", "inputs": [{"name": "x", "type": "number@1"}],
                "outputs": [{"name": "sum", "type": "number@1"}]}
        method = {"id": "custom", "version": 1, "parameters": [{"name": "delta", "default": 4}]}
        self.registry.register(step, [(method, plus)])
        node = self.graph["nodes"][1]
        node.update(stepType={"id": "image.blur", "version": 1}, algorithm={"id": "custom", "version": 1}, params={})
        self.graph["edges"][0]["to"]["port"] = "x"
        result = self.registry.run(self.graph, context={"label": "Échelle 数値"})
        self.assertEqual(result["outputs"], {"source": 7, "scale": 11}, result)

    def test_parallel_steps_overlap(self):
        step = {"id": "test.paced", "outputs": [{"name": "value", "type": "number@1"}]}
        method = {"id": "python", "version": 1, "parameters": [{"name": "value", "default": 1}],
                  "execution": {"reentrant": True}}
        exclusive = dict(method, version=2, execution={"reentrant": True, "exclusive": ["shared"]})
        thread_limited = dict(method, version=3, execution={"reentrant": True, "threadLimit": 2})
        self.registry.register(step, [(entry, paced) for entry in (method, exclusive, thread_limited)])
        ref = {"id": "test.paced", "version": 1}
        nodes = [{"id": name, "stepType": ref, "algorithm": {"id": "python", "version": 1},
                  "params": {"value": value}} for name, value in (("a", 3), ("b", 4))]
        graph = {"schemaVersion": 2, "id": "pair", "nodes": nodes, "edges": []}

        def spans(run):
            self.assertEqual((run["phase"], run["outputs"]), ("complete", {"a": 3, "b": 4}), run)
            self.assertEqual((run["completed"], run["total"]), (2, 2))
            self.assertEqual(run["values"], {"a": {"value": 3}, "b": {"value": 4}})
            return [(run["nodes"][name]["startedMs"], run["nodes"][name]["finishedMs"]) for name in "ab"]

        a, b = spans(self.registry.run(graph, parallel=True, threads=2))
        self.assertTrue(a[0] < b[1] and b[0] < a[1], (a, b))
        if (os.cpu_count() or 1) > 1:  # the default budget is one thread per processor
            a, b = spans(self.registry.run(graph, parallel=True))
            self.assertTrue(a[0] < b[1] and b[0] < a[1], (a, b))
        for threads in (0, 65, 2.0, "4", True):
            with self.assertRaises(ValueError):
                self.registry.run(graph, parallel=True, threads=threads)
        a, b = spans(self.registry.run(graph))
        self.assertGreaterEqual(b[0], a[1])
        a, b = spans(self.registry.run(graph, parallel=True, threads=1))
        self.assertGreaterEqual(b[0], a[1])
        for selected in (exclusive, thread_limited):
            with self.subTest(execution=selected["execution"]):
                for node in nodes:
                    node["algorithm"]["version"] = selected["version"]
                a, b = spans(self.registry.run(graph, parallel=True, threads=2))
                self.assertTrue(a[1] <= b[0] or b[1] <= a[0], (a, b))

    def test_any_whole_thread_limit_fits_the_budget(self):
        step = {"id": "test.limited", "outputs": [{"name": "value", "type": "number@1"}]}
        ref = {"id": "test.limited", "version": 1}
        nodes = [{"id": name, "stepType": ref, "algorithm": {"id": "python", "version": 1}, "params": {}}
                 for name in "ab"]
        graph = {"schemaVersion": 2, "id": "pair", "nodes": nodes, "edges": []}
        # A step takes at least one thread and at most the whole budget, here two.
        for limit, overlap in ((-sys.maxsize, True), (0, True), (2**31 - 1, False), (sys.maxsize, False),
                               (10**30, False)):
            with self.subTest(threadLimit=limit):
                method = {"id": "python", "parameters": [{"name": "delta", "default": 1}],
                          "execution": {"reentrant": True, "threadLimit": limit}}
                registry = Registry(executable)
                registry.register(step, [(method, optional_plus)])
                run = registry.run(graph, parallel=True, threads=2)
                self.assertEqual((run["phase"], run["outputs"]), ("complete", {"a": 1, "b": 1}), run)
                a, b = (run["nodes"][name] for name in "ab")
                self.assertEqual(a["startedMs"] < b["finishedMs"] and b["startedMs"] < a["finishedMs"], overlap, (a, b))

    def test_unknown_step_type_blocks_entire_graph(self):
        self.graph["nodes"][1]["stepType"]["version"] = 99
        run = self.registry.run(self.graph)
        self.assertEqual(run["outputs"], {})
        self.assertIn("number.scale@99", " ".join(run["diagnostics"]))


if __name__ == "__main__":
    unittest.main()

