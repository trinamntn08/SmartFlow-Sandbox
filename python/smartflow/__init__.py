"""Register trusted Python steps and execute version-1 graphs with the native engine."""
import json
from pathlib import Path
import subprocess
import sys


class Registry:
    def __init__(self, executable=None):
        prefix = Path(__file__).resolve().parents[2]
        self.executable = Path(executable) if executable else prefix / "bin" / "smartflow-run.exe"
        self.steps = []

    def register(self, contract, algorithms):
        """algorithms contains pairs of (algorithm descriptor, top-level Python function)."""
        entries = []
        for descriptor, function in algorithms:
            module = sys.modules[function.__module__]
            if getattr(module, function.__name__, None) is not function:
                raise ValueError("The operation must be a named module-level function.")
            entries.append({"descriptor": descriptor, "module": str(Path(module.__file__).resolve()),
                            "function": function.__name__})
        self.steps.append({"contract": contract, "algorithms": entries})

    def run(self, graph, context=None):
        request = {"graph": graph, "context": context or {}, "steps": self.steps, "interpreter": sys.executable}
        process = subprocess.run([self.executable], input=json.dumps(request, allow_nan=False).encode(),
                                 stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if process.returncode:
            raise RuntimeError(process.stderr.decode(errors="replace"))
        return json.loads(process.stdout)

