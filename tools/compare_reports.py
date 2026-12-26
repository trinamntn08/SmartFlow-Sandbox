"""Compare stable SmartFlow CLI report fields between two installs on the current platform."""

import argparse
import copy
import json
import os
from pathlib import Path
import random
import subprocess


def edge(source, target):
    return {"from": {"node": source, "port": "number"},
            "to": {"node": target, "port": "number"}}


def read_example(name):
    path = Path(__file__).resolve().parents[1] / "examples" / name
    return json.loads(path.read_text(encoding="utf-8"))


def graphs():
    number = read_example("number.graph.json")
    number["nodes"][1]["algorithm"]["id"] = "multiply-native"
    yield "example", number
    for name, change in (
        ("missing algorithm", lambda g: g["nodes"][1]["algorithm"].update(version=33)),
        ("missing step type", lambda g: g["nodes"][1]["stepType"].update(version=33)),
        ("unconnected", lambda g: g.update(edges=[])),
        ("bad output", lambda g: g["edges"][0]["from"].update(port="oops")),
        ("bad input", lambda g: g["edges"][0]["to"].update(port="oops")),
        ("bad endpoint", lambda g: g["edges"][0]["to"].update(node="oops")),
        ("duplicate edge", lambda g: g["edges"].append(g["edges"][0])),
        ("duplicate node", lambda g: g["nodes"].append(g["nodes"][0])),
        ("invalid params", lambda g: g["nodes"][1]["params"].update(factor=False)),
        ("self-cycle", lambda g: g.update(edges=[edge("scale", "scale")])),
        ("bad cycle", lambda g: g["edges"].append(edge("scale", "source"))),
        ("fractional version", lambda g: g["nodes"][0]["stepType"].update(version=1.5)),
    ):
        graph = copy.deepcopy(number)
        change(graph)
        yield name, graph

    project = read_example("component.project.json")
    example = project["graphs"][0]
    definitions = {(component["id"], component["version"]): component
                   for component in project["components"]}
    # Send the portable embedded form to both runners, including pre-v2-project installs.
    for node in example["nodes"]:
        if node["stepType"]["id"] == "smartflow.component" and "component" not in node:
            algorithm = node["algorithm"]
            node["component"] = definitions[(algorithm["id"], algorithm["version"])]
    yield "component", example
    for name, change in (
        ("missing inner", lambda g, c: c["graph"]["nodes"][0]["algorithm"].update(version=99)),
        ("bad control", lambda g, c: c["controls"][0].update(param="oops")),
        ("bad inner output", lambda g, c: c["outputs"][0].update(port="oops")),
        ("bad inner input", lambda g, c: c["inputs"][0].update(port="oops")),
        ("self-cycle", lambda g, c: g.update(edges=[edge("tool", "tool")])),
        ("invalid instance", lambda g, c: g["nodes"][1]["algorithm"].update(version=99)),
    ):
        graph = copy.deepcopy(example)
        change(graph, graph["nodes"][1]["component"])
        yield "component " + name, graph

    # A finite graph with a producer for each node necessarily contains a cycle.
    rng = random.Random(12)
    names = list("abcdefg")
    for index in range(60):
        graph = copy.deepcopy(number)
        graph["nodes"] = [dict(graph["nodes"][1], id=name) for name in names]
        graph["edges"] = [edge(rng.choice(names), name) for name in names]
        if index % 2:
            graph["edges"].append(edge(rng.choice(names), rng.choice(names)))
        yield f"cycles {index}", graph

    branches = copy.deepcopy(number)
    branches["nodes"].extend(dict(node, id=node["id"] + "2") for node in number["nodes"])
    branches["edges"].append(edge("source2", "scale2"))
    yield "independent branches", branches


def run(prefix, request):
    runner_name = "smartflow-run.exe" if os.name == "nt" else "smartflow-run"
    result = subprocess.run([prefix / "bin" / runner_name], input=request,
                            capture_output=True, check=True, timeout=30)
    report = json.loads(result.stdout)
    del report["id"], report["elapsedMs"]
    for node in report["nodes"].values():
        for key in ("readyMs", "startedMs", "finishedMs"):
            node.pop(key, None)
    return report


def changed_fields(expected, actual):
    # Python equality treats True and 1 as equal. Compare the JSON types as well.
    return sorted(key for key in expected.keys() | actual.keys()
                  if key not in actual or key not in expected
                  or json.dumps(actual[key], sort_keys=True) != json.dumps(expected[key], sort_keys=True))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    count = 0
    for name, graph in graphs():
        for mode in ("sequential", "parallel"):
            options = {"mode": mode, "threads": 4}
            request = json.dumps({"graph": graph, "options": options}).encode("utf-8")
            expected = run(args.baseline, request)
            actual = run(args.candidate, request)
            fields = changed_fields(expected, actual)
            if fields:
                raise SystemExit(f"{name} ({mode}) changed fields {fields}")
            count += 1
    print(f"{count} CLI reports matched.")


if __name__ == "__main__":
    main()
