# Task: Add matching C++ headers

## Baseline and acceptance

- Baseline: `main` at `31597d9`.
- Every production `.cpp` has a same-name internal header and includes it first, except the desktop and runner entry points.
- Production C++ filenames use lower camel case, for example `workspaceFiles.cpp` and `workspaceFiles.h`.
- Preserve the public API, graph formats, and runtime behavior. Shared workspace widget declarations stay in one class definition.

## Ownership and steps

| Step | Owner | Paths | State |
| --- | --- | --- | --- |
| Add internal headers and use lower camel case for C++ filenames | Primary | `src/` | Complete |
| Enforce the convention and document it | Primary | `tools/`, `CMakeLists.txt`, `docs/` | Complete |
| Verify build, tests and installed host integration | Primary | Build and install trees | Complete |

## Verification

- Release build and all four CTest suites passed, including the header convention check.
- The convention check was also exercised against invalid filenames, missing headers, and incorrect first includes in an isolated temporary tree.
- Install, nine installed Python host tests, external Qt host verification, and the agent setup checker passed.
- No native desktop journey was repeated for this source organization change.
