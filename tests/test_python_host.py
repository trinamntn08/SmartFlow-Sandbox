"""Exercise the installed Python package, native executable, and worker boundary."""
import json
from pathlib import Path
import sys
import unittest

if __name__ == "__main__":
    prefix = Path(sys.argv.pop(1)).resolve()
    executable = None
    if "--runner" in sys.argv:
        index = sys.argv.index("--runner")
        executable = sys.argv[index+1]
        del sys.argv[index:index+2]
    sys.path.insert(0, str(prefix / "python"))
    from smartflow import Registry


def plus(inputs, params, context):
    assert context["label"] == "Échelle 数値"
    return inputs["x"] + params["delta"]


class PythonHostTests(unittest.TestCase):
    def setUp(self):
        self.graph = json.loads((prefix / "examples/number.graph.json").read_text())
        self.registry = Registry(executable)

    def test_bundled_interpreter(self):
        result = self.registry.run(self.graph)
        self.assertEqual(result["outputs"], {"source": 7, "scale": 21}, result)

    def test_host_callable(self):
        descriptor = {"id": "test.add", "version": 1, "title": "Add delta",
                      "inputs": {"x": "number@1"}, "output": {"port": "sum", "schema": "number@1"}}
        algorithm = {"id": "python", "version": 1, "parameters": {"delta": {"default": 4}}}
        self.registry.register(descriptor, [(algorithm, plus)])
        node = self.graph["nodes"][1]
        node.update(contract={"id": "test.add", "version": 1}, algorithm={"id": "python", "version": 1}, params={})
        self.graph["edges"][0]["to"]["port"] = "x"
        report = self.registry.run(self.graph, context={"number": 20, "label": "Échelle 数値"})
        self.assertEqual(report["outputs"]["scale"], 24, report)

    def test_unknown_contract_blocks_entire_graph(self):
        self.graph["nodes"][1]["contract"]["version"] = 99
        run = self.registry.run(self.graph)
        self.assertEqual(run["outputs"], {})
        self.assertIn("number.scale@99", " ".join(run["diagnostics"]))


if __name__ == "__main__":
    unittest.main()

