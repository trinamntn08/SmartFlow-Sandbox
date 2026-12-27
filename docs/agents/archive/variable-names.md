# Task: Improve variable names

## Baseline and acceptance

- Baseline: `main` at `0e8c4ac`; the requested desktop options rename was started before the scope expanded.
- Review production code for unclear short variable names and replace them with descriptive names where useful; retain conventional indices and coordinates. Add concise comments at meaningful section boundaries.
- Preserve execution, editing, document compatibility and the public API.

## Ownership and steps

| Step | Owner | Paths | State |
| --- | --- | --- | --- |
| Review and rename workspace widget variables | ui-builder | `src/workspace/` | Complete |
| Review and rename application and engine variables | Primary and worker | `src/app/`, `src/flow/` | Complete |
| Add section comments | Worker and primary | Production code, public headers and examples | Complete |
| Verify formatting, tests and native desktop | Primary | Build and isolated profile | Complete |

## Verification

- Release build, all four CTest suites, formatting, C++ header and agent setup checks passed.
- Installation, nine installed Python host tests, and external Qt host verification passed.
- Installed desktop automation passed run, edit, close, reopen and rerun with an isolated profile.
- Python SDK and example files passed `py_compile`; C++ string literals were checked against the baseline.
