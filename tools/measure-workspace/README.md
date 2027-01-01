# Native workspace widget timing probe

Build this external host against an installed SDK. It requires the Windows MSVC kit, Qt Test, and an interactive desktop. Run on an idle machine with no other automation. Use a fresh build directory for each installation.

```powershell
$qtKit = 'C:/Qt/6.11.1/msvc2022_64'
$prefix = (Resolve-Path build/install).Path
$probe = "$PWD/build/measure-workspace"
cmake -S tools/measure-workspace -B $probe -G 'Visual Studio 17 2022' -A x64 "-DCMAKE_PREFIX_PATH=$prefix;$qtKit"
cmake --build $probe --config Release
$env:PATH = "$prefix/bin;$qtKit/bin;$env:PATH"
$env:QT_PLUGIN_PATH = "$prefix/bin"
$env:QT_QPA_PLATFORM = 'windows'
& "$probe/Release/qtmeasure.exe" "$prefix/examples/number.project.json" $probe
```

The host uses a temporary recovery profile, a visible 1080 × 720 workspace widget and native callbacks for the number example. It reports milliseconds and verifies the changed field, one workspace signal, saved content and a new revision for file-backed edits. The clock stops at the signal after synchronous recovery. Painting can finish later.

Selection, factor commit, pan, zoom and divider edits use three warm-ups and ten measured samples each. The 64-source case uses one warm-up and five samples. Restore includes widget construction through canvas exposure. The standalone write excludes the workspace widget’s revision check and lock. Memory-only pan uses the same graph with recovery disabled. These measurements have no pass or fail thresholds.

Append `--burst` to run a 64-step component with a progress and preview producer in both scheduling modes. The probe checks the settled output and Gantt row count on every run. Each mode has one checked warm-up pair and five measured cold and cache-primed pairs. The Gantt timing starts when its item model begins resetting and ends at the public progress signal after the widgets refresh. Painting may complete afterward. A held producer also verifies keyboard selection and panning during execution and records cancellation through the return of the Run button.

The follow-up record reports the December 16 native burst timings. [Workspace follow-up measurements](../../docs/agents/archive/workspace-follow-up.md#measurements-and-decisions)
