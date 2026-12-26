# SmartFlow Sandbox repository instructions

Codex/GPT, Gemini and Claude Code share these rules. Setup: [Codex](docs/codex-setup.md), [Gemini/Antigravity](docs/gemini-setup.md), [Claude Code](docs/claude-setup.md).

## Start here

- Check `git status --short --branch` and the intended baseline. Preserve existing edits. Read [README.md](README.md), [host integration](docs/integration.md), and the [verification report](docs/verification.md) for the area being changed.
- Work in this checkout. Launch the native `smartflow-sandbox` executable (`smartflow-sandbox.exe` on Windows) with `SMARTFLOW_TEST_DATA_DIR` for isolated experiments.
- Use the [shared workflow](docs/agents/workflow.md) for implementation and review. For work spanning dependent steps or a session handoff, keep one task record using the [handoff template](docs/agents/handoff_template.md).
- Keep the [system architecture PDF](docs/SmartFlow-Sandbox-System-Architecture.pdf) in sync with the [architecture guide](docs/architecture.md). Refresh the PDF in the same change when component responsibilities, data flows, storage, host interfaces, or its example workflow change. Record the branch and commit examined, update the affected diagrams and source links, and render every page to check readability before committing.

## Repository map

| Paths | Responsibility | Role |
| --- | --- | --- |
| `src/workspace/`, `include/smartflow/workflowWorkspaceWidget.h`, `src/app/desktop/`, `src/app/demo/desktopDemo.*` | Native workspace widget, panels, interactions, workspace UI | `ui-builder` |
| `src/flow/`, `include/smartflow/` (except `include/smartflow/workflowWorkspaceWidget.h`) | Graph types, components, validation, `src/flow/execution/`, `src/flow/persistence/` and Python process bridge | `domain-builder` |
| `python/smartflow/`, `src/runtime/`, `src/app/runner/`, `src/app/demo/` (except `src/app/demo/desktopDemo.*`), `examples/` | Python SDK, runner, registry and host examples | `domain-builder` |
| `tests/core.cpp`, `tests/workspace/`, `tests/workspaceState.cpp`, `tests/test_python_host.py`, `tests/desktop.py` | Core, offscreen Qt, Python boundary, installed desktop checks | Owner of changed behavior |
| `CMakeLists.txt`, `CMakePresets.json`, `cmake/`, `tests/CMakeLists.txt`, `docs/`, agent configuration | Build, packaging, public documentation and shared setup | Primary agent |

The primary agent coordinates public headers, graph schemas, shared workspace widget state and build changes before splitting work. `src/workspace/ui/workspaceUi.cpp` assembles the UI and calls workspace recovery during startup. Assign ownership explicitly when UI and persistence work overlap.

## C++ coding style

Read and follow [the C++ coding style guide](docs/coding-style.md) before editing or reviewing C++ in this repository. Add new style rules there.

## Compatibility and behavior

- Use graph schema version 2 and the `stepType` field. Reject older graph versions, including when nested in a project, workspace or component. Keep the current fixtures and unknown keys round-trippable. Retain unknown step types and algorithms when loading and saving; execution must report unavailable registrations.
- Declare registered steps with typed `Step`, `Port`, `Method` and `Parameter` values. Schema 2 stores the method reference in the `algorithm` field.
- Save projects and recovery with `projectVersion` 2 and one definition per component ID and version. Continue to read version 1 projects containing schema 2 graphs. Keep standalone graphs portable by saving their definitions at graph level and resolving them into nodes in memory. Keep instance step IDs such as `instance.node` stable. Components are one level deep. See the [architecture guide](docs/architecture.md#a5-documents-and-where-they-live).
- Preserve node IDs, wiring, positions and undo/redo behavior. Rejected edits must leave the retained document intact. Preserve atomic recovery writes and stale-writer protection.
- Keep execution work off the UI thread, signal delivery on the UI thread, cancellation cooperative for native operations, and preview values distinct from settled outputs. Context affecting results belongs in cache identity.
- Python operations use trusted registry module paths and named module-level functions in a child process. Keep transport JSON-compatible and UTF-8. Imported documents must not choose arbitrary executable code.
- Keep the SDK and install tree independent of sibling checkouts. Preserve Qt widget ownership and callable lifetime rules documented in [integration.md](docs/integration.md).

## Checks

For a bug fix, first add or extend a test that reproduces the failure. Run it before the fix to confirm it fails for the expected reason.

Use the native configure, build, and install steps in the README for [Windows](README.md#build-and-launch-on-windows) or [Linux](README.md#build-and-launch-on-linux). The application supports CPython 3.9+. The agent setup checker needs Python 3.11+.

| Change | Minimum meaningful verification |
| --- | --- |
| Step types, graph validation or runner | Release build; `ctest --test-dir build -C Release -R '^core$' --output-on-failure` |
| Workspace widget, workspace or interactions | Release build; `ctest --test-dir build -C Release -R '^workspace' --output-on-failure`; observe the affected journey in the native app |
| Python SDK or process bridge | Release build; `ctest --test-dir build -C Release -R '^python-host$' --output-on-failure`; include `core`/`workspace` when their paths change |
| Public API, packaging or host integration | Full CTest suite, install, installed Python checks and external Qt host verification from [integration.md](docs/integration.md) |
| Agent instructions, roles or skills | `python tools/check_agents.py`; `git diff --check` |
| Other documentation | Check referenced paths, examples and commands; `git diff --check` |

Run the full CTest suite before completing an app change. Use `ctest --test-dir build -C Release --output-on-failure` on Windows or `ctest --preset linux-release` on Linux. For desktop changes, also verify the affected journey in a graphical session. Follow [verification.md](docs/verification.md#reproduce-the-checks) for installed checks and record any checks you could not run. Documentation-only agent setup changes can use the source checks.

## Project roles and skills

| Role | Assign | Codex | Antigravity | Gemini CLI | Claude Code |
| --- | --- | --- | --- | --- | --- |
| `ui-builder` | All UI work, including copy, accessibility and interaction fixes | [.toml](.codex/agents/ui-builder.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/ui-builder.md) | [.md](.gemini/agents/ui-builder.md) | [.md](.claude/agents/ui-builder.md) |
| `domain-builder` | Graph types, execution, Python bridge and assigned persistence work | [.toml](.codex/agents/domain-builder.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/domain-builder.md) | [.md](.gemini/agents/domain-builder.md) | [.md](.claude/agents/domain-builder.md) |
| `change-reviewer` | Read-only review of an assigned diff and its evidence | [.toml](.codex/agents/change-reviewer.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/change-reviewer.md) | [.md](.gemini/agents/change-reviewer.md) | [.md](.claude/agents/change-reviewer.md) |

- Assign UI work to `ui-builder` when the client supports delegation. If unavailable, follow that role's instructions directly. For other tasks, delegate when requested or useful within the session's authorization; keep small changes proportional.
- Give each worker the baseline, owned paths, acceptance criteria, compatibility requirements and checks. Workers report changes and evidence without staging or committing. The primary agent owns integration and final validation.
- Keep each role's name, description and instruction body identical in all four formats. Model choices inherit the active session; do not pin a provider model in shared project definitions.
- Shared skills: [smartflow-sandbox-deliver-feature](.agents/skills/smartflow-sandbox-deliver-feature/SKILL.md) and [smartflow-sandbox-review-change](.agents/skills/smartflow-sandbox-review-change/SKILL.md). Claude Code uses thin wrappers in `.claude/skills/`.

## Git and scope

- After completing and verifying each task that changes the repository, commit the task's changes, push them promptly to this repository's remote, and merge them into `main`. If already working on `main`, push the completed commit to `main`; no separate merge is needed. This is the user's standing authorization for SmartFlow Sandbox, subject to any newer instructions or repository protections.
- Keep changes focused and preserve unrelated edits. Verify the destination remote and the commits that will be published before pushing. Do not force-push or overwrite remote work. If the merge or push cannot be completed safely, report the blocker.
- Review the diff and whitespace checks before committing. After staging, also review `git diff --cached` and `git diff --cached --check`.
- Keep build/install trees, local profiles, credentials and personal client overrides out of Git. Do not copy unrelated integrations, footage, generated output, or app-specific SmartSmash rules.
