# Task: Use brace initialization throughout C++

## Baseline and acceptance

- Baseline: `main` at `9d9abd9`, clean working tree.
- Use brace initialization for variable and member declarations, including tests and the host example, where it preserves type deduction, conversions and overload selection.
- Preserve graph and SDK interfaces, object lifetimes, execution and UI behavior; retain other syntax when braces would change the meaning.

## Ownership and steps

| Step | Owner | Paths | State |
| --- | --- | --- | --- |
| Update workspace widget and desktop initializers | ui-builder | `src/workspace/`, `src/app/desktop/` | Complete |
| Update Flow, demo, runner, public, test and host initializers | Primary | `src/flow/`, `src/app/`, `include/`, `tests/`, `examples/qt-host/` | Complete |
| Verify build, tests and native desktop | Primary | Build and isolated profile | Complete |

## Verification

- Release build, all four CTest suites, clang-format, C++ header and agent setup checks passed.
- Installation, nine Python host tests under both system and bundled Python, the Python host example, and external Qt host verification passed.
- Installed desktop automation passed run, edit, close, reopen and rerun with an isolated profile.
- Source parsing was used to audit remaining copy initializers and compare assignment expressions against the baseline. Size-based container constructors retain their original semantics through explicitly constructed values.
