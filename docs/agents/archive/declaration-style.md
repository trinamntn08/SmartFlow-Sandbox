# Task: Separate C++ variable declarations

## Baseline and acceptance

- Baseline: `main` at `6e2ea03`, clean working tree.
- Give production variables their own declarations and use brace initialization for boolean literal defaults.
- Preserve types, initialization order, scopes, public API, and runtime behavior; retain loop declarations where moving them changes scope.

## Ownership and steps

| Step | Owner | Paths | State |
| --- | --- | --- | --- |
| Update workspace widget and desktop declarations | ui-builder | `src/workspace/`, `src/app/desktop/` | Complete |
| Update Flow, demo, runner and public declarations | Primary | `src/flow/`, `src/app/demo/`, `src/app/runner/`, `include/smartflow/` | Complete |
| Verify build, tests and native desktop | Primary | Build and isolated profile | Complete |

## Verification

- Release build, all four CTest suites, clang-format, C++ header and agent setup checks passed.
- Installation, nine Python host tests under both system and bundled Python, and external Qt host verification passed.
- Installed desktop automation passed run, edit, close, reopen and rerun with an isolated profile.
