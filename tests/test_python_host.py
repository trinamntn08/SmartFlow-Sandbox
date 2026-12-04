"""Exercise the installed Python package, native executable, and worker boundary."""
import json
import os
from pathlib import Path
import sys
import time
import unittest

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
        self.assertEqual(project["graphs"][0]["nodes"][1], instance(component, "tool", {"second-factor": 2}))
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

    def test_parallel_steps_overlap(self):
        descriptor = {"id": "test.paced", "version": 1, "inputs": {},
                      "output": {"port": "value", "schema": "number@1"}}
        algorithm = {"id": "python", "version": 1, "parameters": {"value": {"default": 1}},
                     "execution": {"reentrant": True}}
        self.registry.register(descriptor, [(algorithm, paced)])
        ref = {"id": "test.paced", "version": 1}
        nodes = [{"id": name, "contract": ref, "algorithm": {"id": "python", "version": 1},
                  "params": {"value": value}} for name, value in (("a", 3), ("b", 4))]
        graph = {"schemaVersion": 1, "id": "pair", "nodes": nodes, "edges": []}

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

    def test_unknown_contract_blocks_entire_graph(self):
        self.graph["nodes"][1]["contract"]["version"] = 99
        run = self.registry.run(self.graph)
        self.assertEqual(run["outputs"], {})
        self.assertIn("number.scale@99", " ".join(run["diagnostics"]))


if __name__ == "__main__":
    unittest.main()

