# Headless Flow timing probe

Run from the repository root in PowerShell. Use an install produced from the
revision being measured. The baseline install is from `b388e9d`, whose
application sources match `5f0755b`.

```powershell
$prefix = (Resolve-Path out).Path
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
Older baseline installs always discover the editor dependencies.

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
  three flattened steps. Both scale algorithm IDs use the same native callback,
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
