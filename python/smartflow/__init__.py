"""Register trusted Python steps and execute graphs with the native engine."""
from copy import deepcopy
import json
import os
from pathlib import Path
import subprocess
import sys


class Progress(float):
    """Yield Progress(fraction) from a generator step to report its completed fraction, 0 to 1."""


def instance(component, node_id, params=None):
    """Create a graph node with its own component definition and exposed control values."""
    definition = deepcopy(component)
    return {"id": node_id, "stepType": {"id": "smartflow.component", "version": 1},
            "algorithm": {"id": definition["id"], "version": definition["version"]},
            "params": deepcopy(dict(params or {})), "component": definition}


class Registry:
    def __init__(self, executable=None):
        prefix = Path(__file__).resolve().parents[2]
        runner_name = "smartflow-run.exe" if os.name == "nt" else "smartflow-run"
        self.executable = Path(executable) if executable else prefix / "bin" / runner_name
        self.steps = []

    def register(self, step, methods):
        """Declare a step and the methods that can run it.

        step is {"id", "version", "title", "inputs", "outputs"}; a port is {"name", "type", "optional"}.
        methods contains pairs of (method, top-level Python function), where a method is
        {"id", "version", "title", "parameters", "execution"} and a parameter is
        {"name", "label", "default", "min", "max"}. With one output the function returns its value, with
        several a dictionary keyed by port name.
        """
        entries = []
        # Record importable module paths; graph data never chooses the executable code.
        for method, function in methods:
            module = sys.modules[function.__module__]
            if getattr(module, function.__name__, None) is not function:
                raise ValueError("The operation must be a named module-level function.")
            entries.append({"method": method, "module": str(Path(module.__file__).resolve()),
                            "function": function.__name__})
        self.steps.append({"step": step, "methods": entries})

    def run(self, graph, context=None, graph_id=None, parallel=False, threads=None):
        """graph is a graph object, or a project whose active graph or graph_id is run.

        A component instance runs as its steps: the report lists each under "instance.step" and sums them
        up under the instance's own ID.

        parallel runs independent steps at once within a budget of 1 to 64 threads: by default one per
        processor when parallel, otherwise 1. Steps overlap when their method declares
        "execution": {"reentrant": True}.
        """
        workflow_data = graph
        if threads is None:
            threads = min(64, os.cpu_count() or 1) if parallel else 1
        if isinstance(threads, bool) or not isinstance(threads, int) or not 1 <= threads <= 64:
            raise ValueError("threads must be an integer from 1 to 64.")
        request = {"context": context or {}, "steps": self.steps, "interpreter": sys.executable,
                   "options": {"mode": "parallel" if parallel else "sequential", "threads": threads}}
        # The runner accepts either a graph or a project with an optional graph selection.
        if "projectVersion" in workflow_data:
            request["project"] = workflow_data
            if graph_id is not None:
                request["graphId"] = graph_id
        elif graph_id is not None:
            raise ValueError("graph_id selects a graph inside a project.")
        else:
            request["graph"] = workflow_data
        # Keep the host and native runner boundary JSON-compatible and reject non-finite numbers.
        process = subprocess.run([self.executable], input=json.dumps(request, allow_nan=False).encode(),
                                 stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if process.returncode:
            raise RuntimeError(process.stderr.decode(errors="replace"))
        return json.loads(process.stdout)

