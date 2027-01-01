# Python baseline benchmark

From the repository root on Windows, with an idle machine:

```powershell
python tools/measure-python/measure.py build/install --commit (git rev-parse --short HEAD) --kit 'Windows x64 Release; Visual Studio 2022 MSVC 19.37; Qt 6.11.1' --out build/worker-timings.json
```

For a later comparison, pass the other install prefix, source revision, kit and output path. Use the same host Python, worker interpreter version, machine and workload. The bundled interpreter is the default. Use --interpreter to select an external CPython. The default is two warm-up rounds followed by nine recorded rounds, with a round exercising all cases. Sample values and case medians are written as JSON. Each CLI sample launches a fresh runner. Warm-up primes the filesystem, imports and environment without reusing a process or result cache.

- Interpreter startup measures from the parent launch call to the first timestamp in an isolated child. The import probe measures the worker's standard imports, the installed SDK, loading the worker module and importing the registered module, then a short callable body. These are isolated stage measurements and include time spent in the probe's glue code.
- JSON cases time UTF-8 encode and decode in the harness, averaged over 100 repetitions per sample. Raw pipe cases time a binary echo after the child signals readiness, excluding process startup and JSON. These are reference measurements and do not instrument Qt serialization.
- The direct worker cases use the installed worker script and its stdin/stdout protocol. The image is the unmodified source from the installed native contours graph (768 × 480 PNG). The installed native five-step graph and a registered Python echo of the same image are measured via the CLI. The runner receives JSON encoded before timing and full response bytes are drained before timing stops. Decoding and checking the report are outside the wall measurement. The samples assert outputs for custom graphs and the three-object image fixture during preparation.
- The synthetic graphs run one short Python step, eight independent short steps, or four independent steps that sleep 100 ms. The latter two workloads run sequentially and in parallel with two and four threads. Reported per-node durations include the worker bridge. Active-node peak comes from the resulting node time spans.
- Windows GetProcessMemoryInfo reports peak working set for each directly invoked process. Direct worker and native runner memory are recorded separately. Runner measurements exclude its worker descendants, and adding independent per-process peaks would not establish a simultaneous process-tree peak.
