# Task: Organize reusable source by subsystem

## Baseline and acceptance

- Baseline: `main` at `960e4a1`.
- Put Flow and Qt workspace widget implementation files in distinct, easy-to-navigate folders under `src/`, alongside the existing application modules.
- Preserve existing target boundaries, public headers and API, graph formats, and application behavior.

## Ownership and steps

| Step | Owner | Paths | State |
| --- | --- | --- | --- |
| Move source and update build, documentation and role paths | Primary | `src/`, `CMakeLists.txt`, `docs/`, agent definitions | Complete |
| Verify build, tests and installed host integration | Primary | Build and install trees | Complete |

## Verification

- Release build and all four CTest suites passed, including the C++ header convention check.
- Installation, nine installed Python host tests, external Qt host verification, and the agent setup checker passed.
- No native desktop journey was repeated for this source-only relocation.
