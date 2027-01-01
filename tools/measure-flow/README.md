# Headless Flow timing probe

Run from the repository root in PowerShell. Use an install produced from the
revision being measured. The baseline install is from `b388e9d`, whose
application sources match `5f0755b`.

```powershell
$prefix = (Resolve-Path build/install).Path
$qtKit = 'C:/Qt/6.11.1/msvc2022_64'
cmake -S tools/measure-flow -B build/measure-flow -G 'Visual Studio 17 2022' -A x64 "-DCMAKE_PREFIX_PATH=$prefix;$qtKit"
cmake --build build/measure-flow --config Release
$previousPath = $env:PATH
try {
    $env:PATH = "$prefix/bin;$previousPath"
    & ./build/measure-flow/Release/measure-flow.exe "$prefix/examples/component.project.json" |
        Tee-Object build/measure-flow/samples.csv
    if ($LASTEXITCODE -ne 0) { throw "Probe failed with exit code $LASTEXITCODE" }
} finally {
    $env:PATH = $previousPath
}
```

Keep the machine idle during the executable run. In comparisons, use the same
compiler, Qt kit, Release configuration and workloads. Configure a fresh
CMake build directory when changing installs, or reset the cached
`SmartFlow_DIR`.

The probe requests the `Flow` component. With an SDK from Phase 7.3 or later,
configuration fails if this loads Qt Gui, Widgets or Concurrent. To check a
headless install, add `-DCMAKE_DISABLE_FIND_PACKAGE_Qt6Widgets=ON` and
`-DCMAKE_DISABLE_FIND_PACKAGE_Qt6Concurrent=ON` to the configure command.
Older baseline installs always discover the workspace widget dependencies.

For installs that expose `ExecutionPlan`, add `-DMEASURE_PLANS=ON` to the
configure command. Each `execute` series includes compilation. The paired
`plan` series constructs the plan before the warm-up and uses it for all
five samples. Each series starts with a separate empty result cache.

- Validation times one graph of each length (2, 32, 64) with a single native
  constant followed by native multipliers. Each length gets one untimed
  validation and three measured means of 20 validations.
- Execution uses four independent eight-step chains of constant and scale steps
  (32 operations) with one thread in sequential mode and four in parallel mode.
  The sequential component workload reads the installed example and executes its
  three flattened steps. Both scale method IDs use the same native callback,
  so the component measurement has no Python startup or transfer.
- Each execution variant has one warm-up and five timed samples. Empty-cache
  runs clear their cache before each invocation. Repeated runs reuse the same
  cache seeded by warm-up. Hits count only flattened step reports.
- Elapsed times use `std::chrono::steady_clock`. The time to the first observer
  for `execute` includes validation, flattening, scheduling setup and the first
  report build. For `plan` it covers run setup and the first report. Dispatch
  is the gap from that observer to entry of
  the first native operation. The total includes all observer work, execution
  and runner cleanup. With all operations reused, callback and dispatch fields
  are empty.
- The probe checks graph validity, terminal results, operation counts and cache
  hits. It sets no timing thresholds.

## Execution event backlog probe

Configure the optional Windows probe with a current installed SDK. It requires
`ExecutionPlan` and runs without Qt Widgets. Keep the machine idle while it
runs. Use a fresh build directory per SDK revision.

```powershell
$prefix = (Resolve-Path build/install).Path
$qtKit = 'C:/Qt/6.11.1/msvc2022_64'
$probe = "$PWD/build/measure-flow-events"
cmake -S tools/measure-flow -B $probe -G 'Visual Studio 17 2022' -A x64 "-DCMAKE_PREFIX_PATH=$prefix;$qtKit" -DMEASURE_EVENTS=ON
cmake --build $probe --config Release --target measure-flow-events
$previousPath = $env:PATH
try {
    $env:PATH = "$prefix/bin;$previousPath"
    $run = Start-Process "$probe/Release/measure-flow-events.exe" -ArgumentList '7' -WindowStyle Hidden -Wait -PassThru `
        -RedirectStandardOutput "$probe/samples.csv" -RedirectStandardError "$probe/cancellation.txt"
    if ($run.ExitCode -ne 0) { throw "Event probe failed with exit code $($run.ExitCode)" }
    python -B tools/measure-flow/summarize_events.py "$probe/samples.csv" "$probe/cancellation.txt"
} finally {
    $env:PATH = $previousPath
}
```

- The direct workload publishes 32 previews per branch, the helper-thread
  workload 256, and the slow-observer workload 160 with a requested 1 ms delay
  per snapshot. The scoped workload publishes 128 previews per branch inside
  a component with four independent eight-step chains.
- The probe checks every provisional event's per-branch sequence in the
  downstream preview callback. A separate preflight checks progress ordering,
  preview withdrawal, cancellation, and propagation of observer exceptions
  after operations stop.
- A cold run clears its result cache before each invocation. A warm run primes
  that cache once. Both reuse a precompiled plan and the same inputs within a
  workload. The executable takes the sample count, defaulting to seven.
- Peak outstanding counts previews offered by the producers that have yet to
  reach the downstream preview callback. It is sampled at submission and
  includes in-flight work. Observer counts refer to published snapshots.
  Working set is sampled from the host process at observer entry.
- Cancellation is elapsed time from the observer's stop request to the
  returned cancelled report. Qt workspace widget delivery and Python process buffers
  are outside this probe's scope.

The follow-up record reports the measured backlog, timing distribution and cancellation results for the December 16 SDK. [Workspace follow-up measurements](../../docs/agents/archive/workspace-follow-up.md#measurements-and-decisions)
