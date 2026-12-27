# Task: Add stateful Flow model classes

## Baseline and acceptance

- Baseline: `main` at `6cbf83e`, clean working tree.
- Provide stateful `Component`, `Document`, and `Project` classes with separately declared public interfaces and implementations in their corresponding Flow modules.
- Retain existing functions and version-1 behavior, unavailable and unknown data, atomic rejected changes, and installed host compatibility.

## Ownership and steps

| Step | Owner | Paths | State |
| --- | --- | --- | --- |
| Implement model classes and integrate their use | Primary | `include/smartflow/`, `src/flow/`, `src/app/runner/` | Complete |
| Test model behavior and installed hosts | Primary | `tests/core.cpp`, `examples/qt-host/`, documentation | Complete |

## Verification

- Release build, all four CTest suites, formatting, C++ header and agent setup checks passed.
- Core checks cover state ownership, rejected replacements, unavailable components, graph switching, component creation and unknown project/view keys.
- Installation, nine Python host tests under both system and bundled Python, the external Qt host, and a separately built Flow host using all three new classes passed.
- Installed desktop automation passed run, edit, close, reopen and rerun. The component project also produced 42 in Use mode with an isolated profile.
