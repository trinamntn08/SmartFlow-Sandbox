# Task: Organize application source into modules

## Baseline and acceptance

- Baseline: `main` at `0b42480`.
- Separate desktop startup and Viewer, command-line startup, shared demo operations, and application assets into clear locations.
- Preserve application behavior, public APIs, graph formats, and installed executables.

## Ownership and steps

| Step | Owner | Paths | State |
| --- | --- | --- | --- |
| Move source and resources; update build and source navigation | Primary | `src/app/`, `resources/`, `CMakeLists.txt`, documentation and agent definitions | Complete |
| Verify build, tests and installed host integration | Primary | Build and install trees | Complete |

## Verification

- Release build and all three CTest suites passed.
- Installation, nine installed Python host tests, Python host example, and external Qt host `--verify` passed.
- Agent setup checker passed. No native desktop journey was repeated for this source-only relocation.
