"""Run from an installed prefix with its python directory on PYTHONPATH."""
import json
from pathlib import Path
from smartflow import Registry


def offset(inputs, params, context):
    return inputs["value"] + params["amount"]


def main():
    # Register a host function under a versioned step type and algorithm.
    registry = Registry()
    step_type = {"id": "sample.offset", "version": 1, "title": "Offset",
                 "inputs": {"value": "number@1"}, "output": {"port": "value", "schema": "number@1"}}
    algorithm = {"id": "add", "version": 1, "title": "Add offset",
                 "parameters": {"amount": {"default": 1, "label": "Amount"}}}
    registry.register(step_type, [(algorithm, offset)])
    # Reuse the sample source and replace its scale node with the registered offset.
    graph = json.loads(Path(__file__).with_name("number.graph.json").read_text())
    graph["nodes"][1] = {"id": "offset", "stepType": {"id": "sample.offset", "version": 1},
                         "algorithm": {"id": "add", "version": 1}, "params": {"amount": 5}}
    graph["edges"][0]["to"] = {"node": "offset", "port": "value"}
    # The native runner returns a report containing each node's settled output.
    run = registry.run(graph)
    assert run["phase"] == "complete" and run["outputs"]["offset"] == 12, run
    print(json.dumps(run["outputs"]))


if __name__ == "__main__":
    main()

