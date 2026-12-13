import sys
import time

entry = time.perf_counter_ns()
mode = sys.argv[1]
if mode == "pipe":
    print("ready", flush=True)
    data = sys.stdin.buffer.read(int(sys.argv[2]))
    sys.stdout.buffer.write(data)
    sys.stdout.buffer.flush()
elif mode == "startup":
    print(entry)
else:
    import contextlib
    import importlib.util
    import inspect
    import json
    from pathlib import Path

    standard = time.perf_counter_ns()
    worker_file, operation_file = map(Path, sys.argv[2:])
    sys.path.insert(0, str(worker_file.parents[1]))
    from smartflow import Progress

    sdk = time.perf_counter_ns()
    spec = importlib.util.spec_from_file_location("benchmark_worker", worker_file)
    worker = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(worker)
    bootstrap = time.perf_counter_ns()
    module = worker.load_module(operation_file)
    registered = time.perf_counter_ns()
    assert module.short({}, {"value": 7}, {}) == 8
    operation = time.perf_counter_ns()
    print(json.dumps([entry, standard, sdk, bootstrap, registered, operation]))
