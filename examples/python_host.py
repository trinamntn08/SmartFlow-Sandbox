"""Run from an installed prefix with its python directory on PYTHONPATH."""
import json
from pathlib import Path
from smartflow import Registry


def offset(inputs, params, context):
    return inputs["value"] + params["amount"]


def main():
    # Register a host function under a versioned step type and method.
    registry = Registry()
    step = {"id": "sample.offset", "title": "Offset",
            "inputs": [{"name": "value", "type": "number@1"}],
            "outputs": [{"name": "value", "type": "number@1"}]}
    method = {"id": "add", "title": "Add offset",
              "parameters": [{"name": "amount", "label": "Amount", "default": 1}]}
    registry.register(step, [(method, offset)])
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

