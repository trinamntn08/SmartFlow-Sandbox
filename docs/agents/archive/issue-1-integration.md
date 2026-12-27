# Task: integrate the three GitHub issue 1 attachments

## Baseline and acceptance

- Starting branch: `main`, commit `079322200dd7c8f75d4e4f8bec3fb6e02d4aa178`; clean checkout.
- Source: [issue 1](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/1), the only issue returned by the all-state issue listing on 2026-12-04.
- Downloaded all three attachments into ignored `build/issue-1/`: `README.md`, `01-project-file-and-execution-engine.md`, `02-components-and-use-mode.md`. The latter two contain full diffs for recorded commits `3ad34a7` and `9361e2f`, based on this checkout's starting commit. Applied the diffs in that order after checking applicability.
- Acceptance: review and integrate both patches, complete Use mode coverage and documentation, preserve version-1 compatibility and recovery, verify Release, all CTest suites, installed Python, external Qt host and the affected native journey.
- The attachment README's later editing-comfort, typed-data and template-hardening ideas have no implementation in these patches and are outside this integration.

Downloaded source checksums (SHA-256):

| Attachment | Source | SHA-256 |
| --- | --- | --- |
| `README.md` | [Attachment](https://github.com/user-attachments/files/35871741/README.md) | `960A69560040C4103EED4E66DD08F55B60DCB354CA8C242601BE2A3BEC87063E` |
| `01-project-file-and-execution-engine.md` | [Attachment](https://github.com/user-attachments/files/35871740/01-project-file-and-execution-engine.md) | `5BCB699ED433C2B82AA37AEA3AD18565A7C520B4F85701E2ADAEBDCFD2819EAB` |
| `02-components-and-use-mode.md` | [Attachment](https://github.com/user-attachments/files/35871742/02-components-and-use-mode.md) | `F71E8B0F33B40E34CEE0B433D07126E6AA24030F2F47B0C6C91AF288B832AF34` |

## Ownership and steps

| Step | Owner/role | Exclusive paths | Dependencies | State |
| --- | --- | --- | --- | --- |
| Import, domain corrections, documentation, build and final verification | Primary | Domain, Python, build, examples and documentation | Downloaded patches | Verified |
| Review and complete workspace widget and Use mode | ui-builder | Workspace widget, canvas, workspace, inspection, workspace.h, main and workspace widget/desktop tests | Imported patches | Verified |
| Independent domain and SDK review | change-reviewer | Read-only domain/build/SDK diff | Imported patches | Verified after corrections |

## Verification

| Command or native journey | Result | Evidence or gap |
| --- | --- | --- |
| Both extracted patches, sequential applicability | Pass | First `git apply --check` against HEAD; second against first patch |
| Release configure and build | Pass | `cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH=C:/Qt/6.11.1/msvc2022_64`; `cmake --build build --config Release --parallel 8` |
| Core CTest after domain corrections | Pass | `ctest --test-dir build -C Release -R '^core$' --output-on-failure` |
| Full CTest after all source corrections | Pass | `ctest --test-dir build -C Release --output-on-failure`: 3/3 suites, 24.98 seconds |
| Installation | Pass | `cmake --install build --config Release --prefix "$PWD/out"` |
| Installed Python with external 3.13.14 | Pass | `python tests/test_python_host.py out -v`: 6 tests |
| Installed Python with bundled 3.10.5 | Pass | `out/libexec/python/python.exe tests/test_python_host.py out -v`: 6 tests |
| Installed Python host example | Pass | `PYTHONPATH=out/python`, `python out/examples/python_host.py`: offset 12, source 7 |
| External Qt host | Pass | Configured `out/examples/qt-host` into `build-host` against `out` and Qt 6.11.1; Release build; `embedded-flow.exe --verify` exited 0 |
| Native installed journey | Pass | Component example in Use: 42, factor edit to 4 produces 56, Undo/Redo restores 3/4; close/reopen without document or `--use` restores Use and factor 4, rerun 56; Build displays component and per-inner-step Gantt. Captures: `build/issue-1/installed-use-edited.png`, `installed-use-recovered.png` |
| Native component expansion | Pass | Components > Expand selected component retained wiring and factor 4, ran to 56, and Undo restored the instance. Captures: `build/issue-1/installed-expanded.png`, `installed-build-restored.png`. Experimental app closed afterward. |
| Agent instructions and whitespace | Pass | `python tools/check_agents.py`; `git diff --check` |

## Review corrections

- Component summaries now map provisional values through their exposed output names, including non-primary inner ports. Use mode selects the requested provisional port separately from settled values.
- Execution rejects unsupported component step type versions and an algorithm reference that differs from its embedded definition; opening and saving the document still preserves it.
- Execution validates every exposed input, output and control against available registrations, even when an output has no external wire. Missing registrations continue to produce scoped diagnostics.
- Inner parameter validation applies instance control overrides first. A valid override can replace an invalid saved default; its result matches expanding the instance. Controls offered for creation come from declared algorithm fields, while unknown saved parameters remain in the body.
- Pending Use mode control edits are silenced and rebuilt on graph or document replacement, including replacements that reuse graph and tool IDs.
- Added five Use mode workspace widget journeys and domain regressions. Core invariant failures now identify their source line. Corrected a dangling JSON proxy and stale widget lookup in the new test code.
- Independent domain review found no remaining actionable defects after corrections. The workspace widget owner reviewed all imported UI changes.

## Resume

- The user requested finalization after integration; this record and both patches are included in the local integration commit. No push or GitHub issue mutation was requested.
- Both patches are integrated, review corrections and missing Use mode tests/documentation are complete, and all required current-machine checks passed. Downloaded originals and generated verification artifacts remain ignored under `build/issue-1/`.
- No remaining implementation work or blocking findings. The scripted desktop comparison and original screenshots were not repeated; clean-machine installation and other platforms remain untested.
