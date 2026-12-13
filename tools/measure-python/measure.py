import argparse
import ctypes
from ctypes import wintypes
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import platform
import statistics
import subprocess
import sys
import time
from collections import defaultdict


class ProcessMemory(ctypes.Structure):
    _fields_ = [
        ("cb", wintypes.DWORD),
        ("PageFaultCount", wintypes.DWORD),
        *((field, ctypes.c_size_t) for field in (
            "PeakWorkingSetSize", "WorkingSetSize", "QuotaPeakPagedPoolUsage", "QuotaPagedPoolUsage",
            "QuotaPeakNonPagedPoolUsage", "QuotaNonPagedPoolUsage", "PagefileUsage", "PeakPagefileUsage"
        )),
    ]


query_memory = ctypes.WinDLL("psapi", use_last_error=True).GetProcessMemoryInfo
query_memory.argtypes = [wintypes.HANDLE, ctypes.POINTER(ProcessMemory), wintypes.DWORD]
query_memory.restype = wintypes.BOOL


def peak_working_set(process):
    counters = ProcessMemory()
    counters.cb = ctypes.sizeof(counters)
    if not query_memory(int(process._handle), ctypes.byref(counters), counters.cb):
        raise ctypes.WinError(ctypes.get_last_error())
    return counters.PeakWorkingSetSize / (1024 * 1024)


def run(command, payload=None):
    start = time.perf_counter_ns()
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE) as process:
        response, errors = process.communicate(payload, timeout=30)
        wall_ms = (time.perf_counter_ns() - start) / 1e6
        if process.returncode:
            raise RuntimeError(errors.decode("utf-8", errors="replace"))
        peak = peak_working_set(process)
    return response, {"wall_ms": wall_ms, "peak_working_set_mib": peak}


def encode(value):
    return json.dumps(value, separators=(",", ":"), ensure_ascii=False, allow_nan=False).encode("utf-8")


workdir = Path(__file__).resolve().parent
operation = workdir / "operation.py"
probe = workdir / "probe.py"
reference = {"id": "benchmark.python", "version": 1}


def benchmark_graph(count=1, algorithm="short", image=False):
    return {
        "schemaVersion": 1, "id": "benchmark", "edges": [],
        "nodes": [
            {"id": f"step-{index}", "contract": reference, "algorithm": {"id": algorithm, "version": 1},
             "params": {} if image else {"value": index}}
            for index in range(count)
        ],
    }


def request(interpreter, graph, threads=1, algorithm=None, image=None):
    steps = []
    if algorithm:
        steps.append({
            "contract": {**reference, "inputs": {},
                         "output": {"port": "value", "schema": "image@1" if image else "number@1"}},
            "algorithms": [{
                "descriptor": {"id": algorithm, "version": 1, "execution": {"reentrant": True},
                               "parameters": {} if image else {"value": {"default": 0}}},
                "module": str(operation), "function": algorithm,
            }],
        })
    return {
        "graph": graph, "context": {"image": image} if image else {}, "steps": steps,
        "interpreter": str(interpreter),
        "options": {"mode": "parallel" if threads > 1 else "sequential", "threads": threads},
    }


def run_graph(runner, payload, expected_outputs=None):
    body, result = run([runner], payload)
    report = json.loads(body)
    if report["phase"] != "complete" or report["completed"] != report["total"]:
        raise RuntimeError(report["diagnostics"])
    if expected_outputs is not None and report["outputs"] != expected_outputs:
        raise RuntimeError("Unexpected graph outputs.")
    spans = {key: (node["startedMs"], node["finishedMs"]) for key, node in report["nodes"].items()}
    times = {key: stop - start for key, (start, stop) in spans.items()}
    active = peak_active = 0
    events = [(time_ms, change) for start, stop in spans.values() if stop > start
              for time_ms, change in ((start, 1), (stop, -1))]
    for _, change in sorted(events):
        active += change
        peak_active = max(active, peak_active)
    result.update(engine_ms=report["elapsedMs"], node_median_ms=statistics.median(times.values()),
                  node_sum_ms=sum(times.values()), peak_active_nodes=peak_active,
                  nodes_per_second=report["completed"] * 1000 / result["wall_ms"],
                  request_bytes=len(payload), response_bytes=len(body))
    result.update({f"node_{key}_ms": value for key, value in times.items()})
    return report, result


def direct_worker(python, worker, algorithm, payload, expected):
    response, result = run([*python, worker, operation, algorithm], payload)
    assert json.loads(response) == {"value": expected}
    result.update(request_bytes=len(payload), response_bytes=len(response))
    return result


def startup(python):
    start = time.perf_counter_ns()
    response, result = run([*python, probe, "startup"])
    result["launch_to_probe_entry_ms"] = (int(response) - start) / 1e6
    return result


def import_stages(python, worker):
    response, result = run([*python, probe, "imports", worker, operation])
    times = json.loads(response)
    names = ("stdlib_imports_ms", "sdk_import_ms", "worker_module_load_ms",
             "registered_module_load_ms", "short_operation_body_ms")
    result.update({name: (b - a) / 1e6 for name, a, b in zip(names, times, times[1:])})
    return result


def pipe_roundtrip(python, payload):
    with subprocess.Popen([*python, probe, "pipe", str(len(payload))],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as process:
        if process.stdout.readline().strip() != b"ready":
            raise RuntimeError("Pipe probe could not start.")
        start = time.perf_counter_ns()
        process.stdin.write(payload)
        process.stdin.flush()
        echo = process.stdout.read(len(payload))
        elapsed = (time.perf_counter_ns() - start) / 1e6
        assert echo == payload
        process.wait(timeout=30)
        assert process.returncode == 0
    return {"round_trip_ms": elapsed, "bytes_each_way": len(payload)}


def json_work(value):
    # Batch small measurements so the clock does not dominate each call.
    count = 100
    start = time.perf_counter_ns()
    for _ in range(count):
        data = encode(value)
    encoded = time.perf_counter_ns()
    for _ in range(count):
        recovered = json.loads(data)
    decoded = time.perf_counter_ns()
    assert recovered == value
    return {"encode_ms": (encoded - start) / count / 1e6,
            "decode_ms": (decoded - encoded) / count / 1e6, "bytes": len(data)}


def parse_args():
    parser = argparse.ArgumentParser(description="Measure an installed SmartFlow Windows build.")
    parser.add_argument("prefix", type=Path)
    parser.add_argument("--commit", required=True, help="Provenance of the installed binaries.")
    parser.add_argument("--kit", required=True, help="Compiler and Qt used to build the install.")
    parser.add_argument("--interpreter", type=Path, help="Defaults to the bundled interpreter.")
    parser.add_argument("--samples", type=int, default=9)
    parser.add_argument("--warmups", type=int, default=2)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    if args.samples < 1 or args.warmups < 0:
        parser.error("Use at least one sample and a nonnegative warm-up count.")
    return args


def main():
    args = parse_args()
    prefix = args.prefix.resolve()
    interpreter = (args.interpreter or prefix / "libexec/python/python.exe").resolve()
    python = [interpreter, "-I", "-X", "utf8", "-u"]
    runner = prefix / "bin/smartflow-run.exe"
    worker = prefix / "python/smartflow/worker.py"
    image_graph = json.loads((prefix / "examples/image-contours.graph.json").read_text(encoding="utf-8"))
    native_image_payload = encode(request(interpreter, image_graph))
    report, _ = run_graph(runner, native_image_payload)
    assert report["values"]["contours"]["objects"] == 3
    image = report["outputs"]["source"]
    assert (image["format"], image["width"], image["height"]) == ("png", 768, 480)
    small_value = {"inputs": {}, "params": {"value": 7}, "context": {"text": "Échelle 数値"}}
    image_value = {"inputs": {}, "params": {}, "context": {"image": image}}
    small_payload, image_payload = map(encode, (small_value, image_value))
    image_result = {"step-0": image}
    image_copy_payload = encode(request(interpreter, benchmark_graph(algorithm="echo_image", image=True),
                                        algorithm="echo_image", image=image))
    cases = {
        "interpreter_startup": lambda: startup(python),
        "import_stages": lambda: import_stages(python, worker),
        "json_short": lambda: json_work(small_value),
        "json_image": lambda: json_work(image_value),
        "raw_pipe_short": lambda: pipe_roundtrip(python, small_payload),
        "raw_pipe_image": lambda: pipe_roundtrip(python, image_payload),
        "direct_worker_short": lambda: direct_worker(python, worker, "short", small_payload, 8),
        "direct_worker_image": lambda: direct_worker(python, worker, "echo_image", image_payload, image),
        "native_image_demo": lambda: run_graph(runner, native_image_payload)[1],
        "python_image_echo": lambda: run_graph(runner, image_copy_payload, image_result)[1],
    }
    for count, algorithm in ((1, "short"), (8, "short"), (4, "paced")):
        for threads in ((1,) if count == 1 else (1, 2, 4)):
            expected = {f"step-{index}": index + 1 for index in range(count)}
            payload = encode(request(interpreter, benchmark_graph(count, algorithm), threads, algorithm))
            cases[f"python_{algorithm}_{count}_threads_{threads}"] = (
                lambda payload=payload, expected=expected: run_graph(runner, payload, expected)[1]
            )
    samples = defaultdict(list)
    for index in range(-args.warmups, args.samples):
        for name, measure in cases.items():
            value = measure()
            if index >= 0:
                samples[name].append(value)
    result = {
        "provenance": {
            "commit": args.commit, "kit": args.kit, "install": str(prefix),
            "utc": datetime.now(timezone.utc).isoformat(), "platform": platform.platform(),
            "processor": platform.processor(), "logical_cpus": os.cpu_count(),
            "harness_python": sys.version, "worker_python": subprocess.check_output(
                [*python, "-c", "import sys; print(sys.version)"], text=True).strip(),
            "interpreter": str(interpreter), "samples": args.samples, "warmups": args.warmups,
            "image_base64_bytes": len(image["data"]),
        },
        "cases": {
            name: {
                "median": {metric: statistics.median(sample[metric] for sample in values)
                           for metric in values[0]},
                "samples": values,
            }
            for name, values in samples.items()
        },
    }
    args.out.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(args.out.resolve())


if __name__ == "__main__":
    main()
