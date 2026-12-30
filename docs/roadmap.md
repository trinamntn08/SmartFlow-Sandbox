# SmartFlow Sandbox refactoring roadmap

## Shared host SDK

The [editing and operation APIs](../sdk/typescript/README.md#edit-and-restore) support browser graph changes, automatic card placement, history and single-step hosts. The native SDK exposes draft checks and a common process response handler.

The [shared SDK](integration.md#typescript-and-portable-diagnostics) adds reusable TypeScript bindings, portable diagnostics, common workspace defaults, integer constraints and a native JSON process helper. The host interfaces and data flow are in the [architecture guide](architecture.md#shared-sdk-and-worker-transport).

## Portable scheduling follow-up

Completed in [0b5bd78](https://github.com/trinamntn08/SmartFlow-Sandbox/commit/0b5bd7866b9516ae1f2df082388bfe382f4e66b6) after the original milestones. The installed C++ library and the freestanding WebAssembly module expose a single-use coordinator for hosts that run operations themselves. It shares readiness and capacity accounting with the native scheduler. The Qt runner retains its execution plans, resource policies and result cache. [Build and integrate](integration.md#external-event-loop-and-webassembly) · [Platform results](verification.md#portable-scheduling)

## Baseline and acceptance

This roadmap records the December 13 milestones. The work started on `codex/refactorization` at `5f0755b` and used `b388e9d` as its verified application baseline. All 38 tasks across Phases 0–8 are complete. The December 16 follow-up has its own 26-card implementation and verification record. [Integrated checkpoints](#integrated-checkpoints) · [Workspace follow-up](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/docs/agents/archive/workspace-follow-up.md)

The goal is a single workflow engine that the desktop workspace widget, embedded Qt hosts and headless C++ and Python hosts can use independently. Keep each step releasable. See the [current architecture](architecture.md), [host integration](integration.md) and [verification guide](verification.md).

| Milestone | Phases | Completion condition |
| --- | --- | --- |
| M1 · Reliability | 0–1 | Repeatable baseline, readable saves, checked outputs and correct cache reuse |
| M2 · Domain | 2–3 | Typed graph operations, indexed validation and responsive view changes |
| M3 · Execution | 4–5 | Reusable plans and independently testable scheduling, previews, reporting and caching |
| M4 · Workspace | 6 | Explicit ownership of edits, history, recovery, run state and view updates |
| M5 · SDK | 7 | External hosts use the installed engine independently of the sample application |
| M6 · Performance | 8 | Measured decision on Python startup, concurrency and payload handling |

### Implemented architecture

This diagram traces requests through the architecture at the December 13 closeout. The current design traces the workspace state and UI boundaries. [Current architecture](architecture.md#b1-where-the-code-lives)

```mermaid
flowchart LR
    Desktop[Desktop app] --> Widget[Qt workspace]
    Host[C++ host] --> Widget
    Widget --> Workspace[Workspace controller]
    Workspace --> Document[Document and history]
    Document --> Files[Project files and recovery]
    Workspace --> Runs[Execution controller]
    Runs --> Flow
    Host --> Flow
    Python[Python SDK] --> CLI[smartflow-run]
    CLI --> Flow
    subgraph Engine[Flow library]
        Flow[Graph execution API] --> Compiler[Validation and compilation]
        Compiler --> Plan[Immutable plan]
        Plan --> Session[Run session and scheduler]
        Session --> Cache[Result cache]
        Session --> Reports[Previews and reports]
    end
    Session --> Native[Native callable]
    Session --> Bridge[Python bridge]
    Bridge --> Worker[Python worker process]
```

### Compatibility requirements

- Preserve valid graphs, workspaces and projects. Round-trip the [reference fixtures](../tests/fixtures), unknown project keys and unavailable registrations. Report missing implementations before executing any node.
- Preserve node IDs, wiring, positions, graph-specific undo and redo, and selection. Rejected edits leave the retained document and history intact. Keep embedded components self-contained, preserve scoped step IDs and reject nesting.
- Keep recovery atomic, retain revision checks under the file lock and support workspace or project recovery snapshots with the current graph version. Preserve memory-only embedded sessions.
- Keep execution off the UI thread and Qt signals on it. Respect callback lifetimes, widget ownership, cooperative cancellation, scheduling limits and the distinction between previews and settled values.
- Preserve public C++ headers, CMake targets, Python SDK calls, report fields and UTF-8 JSON transport. Only the trusted host registry supplies executable paths and named Python functions.

## Ownership and steps

The role names, model choices and assignments below are historical. For new work, use the [current roles](agents/project.md) and [shared workflow](agents/workflow.md).

Read [AGENTS.md](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/main/AGENTS.md), the [shared workflow](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/docs/agents/workflow.md) and [C++ style guide](coding-style.md) before editing. Give **each worker one bounded assignment at a time**. Use the phase's paths and test suite unless the item narrows them. Start from the named modules and reuse existing classes. Proposed names describe responsibilities and can be adapted to fit the code.

### Model and reasoning by role

These are recommendations for individual sessions. Shared [project roles](codex-setup.md) inherit the active session model. Select the model and reasoning effort when dispatching an assignment if the client supports it. Keep the primary on `gpt-6.3-astra` with high effort for architecture decisions, integration and final verification.

| Owner | Scope | Recommended model | Reasoning effort |
| --- | --- | --- | --- |
| Primary | Shared interfaces, build files, documentation, integration and publication | `gpt-6.3-astra` | high |
| `domain-builder` | Flow, runner, Python, demo, headless persistence and their behavior tests | `gpt-6.2-sol` | medium |
| `ui-builder` | Workspace, desktop, workspace widget tests and user-facing changes | `gpt-6.2-sol` | medium |
| `ui-builder` | Native observation and measurement only | `gpt-6.1-terra` | low |
| `change-reviewer` | Independent read-only review of the integrated diff and evidence | `gpt-6.3-astra` | high |
| Existing task owner | Optional isolated documentation edits or straightforward test cases | `gpt-6-luna` | medium |

### Model and reasoning by task

Use the settings below for the work in each row. The [role defaults](#model-and-reasoning-by-role) apply to coordination, final review and work outside the table. Repeated IDs identify separate assignments. Check the [parallel schedule](#parallel-schedule) before handing a shared file to another worker. For completed tasks, the settings apply to future reruns.

| Task | Assignment | Owner | Recommended model | Reasoning effort |
| --- | --- | --- | --- | --- |
| 0.1 | Check the starting tree and prepare the baseline | Primary | `gpt-6.2-sol` | low |
| 0.2 | Repeat the Release build, installation and host checks | Primary | `gpt-6.2-sol` | low |
| 0.2 | Observe the installed desktop journey | `ui-builder` | `gpt-6.1-terra` | low |
| 0.3 | Measure validation, execution, caching and Python costs | `domain-builder` | `gpt-6.2-sol` | low |
| 0.3 | Measure native editing, saving and recovery | `ui-builder` | `gpt-6.1-terra` | low |
| 1.1 | Fix the save limit and verify atomic replacement | `domain-builder` | `gpt-6.2-sol` | low |
| 1.1 | Correct workspace widget recovery if the workspace check exposes a gap | `ui-builder` | `gpt-6.2-sol` | medium |
| 1.2a | Validate settled numeric outputs and exercise the Python host | `domain-builder` | `gpt-6.2-sol` | medium |
| 1.2a | Test invalid cached values after 1.1 releases the core tests | `domain-builder` | `gpt-6.2-sol` | medium |
| 1.2b | Extend validation to registered schemas and multiple ports | `domain-builder` | `gpt-6.2-sol` | medium |
| 1.3a | Include effective parameters in cache identity | `domain-builder` | `gpt-6.2-sol` | medium |
| 1.3b | Define implementation identity and context reuse | `domain-builder` | `gpt-6.2-sol` | medium |
| 1.3c | Centralize Flow cache capacity and eviction | `domain-builder` | `gpt-6.2-sol` | medium |
| 1.3c | Trace cancellation, then integrate workspace cache merging | `ui-builder` | `gpt-6.2-sol` | medium |
| 2.1 | Introduce typed references and endpoints | `domain-builder` | `gpt-6.2-sol` | high |
| 2.2 | Build graph views and preserve JSON round trips | `domain-builder` | `gpt-6.2-sol` | high |
| 2.3 | Resolve descriptors, defaults and execution policies | `domain-builder` | `gpt-6.2-sol` | high |
| 2.4 | Migrate graph consumers through adapters | `domain-builder` | `gpt-6.2-sol` | high |
| 3.1 | Index the graph and check cycles | `domain-builder` | `gpt-6.2-sol` | high |
| 3.2 | Separate checks and preserve scoped diagnostics | `domain-builder` | `gpt-6.2-sol` | high |
| 3.3 | Reuse validation across workspace widget refreshes | `ui-builder` | `gpt-6.2-sol` | high |
| 4.1 | Compile immutable execution plans | `domain-builder` | `gpt-6.3-astra` | high |
| 4.2 | Define plan lifetime and callable ownership | `domain-builder` | `gpt-6.3-astra` | high |
| 4.3 | Reuse plans in the engine | `domain-builder` | `gpt-6.3-astra` | high |
| 4.3 | Invalidate workspace widget plans and handle graph switches | `ui-builder` | `gpt-6.3-astra` | high |
| 5.1 | Extract cache operations | `domain-builder` | `gpt-6.3-astra` | high |
| 5.2 | Extract reporting and component projections | `domain-builder` | `gpt-6.3-astra` | high |
| 5.3 | Isolate mutable state in each run session | `domain-builder` | `gpt-6.3-astra` | high |
| 5.4 | Extract preview propagation and retraction | `domain-builder` | `gpt-6.3-astra` | high |
| 5.5 | Extract readiness, resource limits and scheduling | `domain-builder` | `gpt-6.3-astra` | high |
| 5.6 | Consolidate cancellation, joins and shutdown | `domain-builder` | `gpt-6.3-astra` | high |
| 6.1 | Encapsulate document edits | `ui-builder` | `gpt-6.2-sol` | high |
| 6.2 | Isolate graph history and draft lifetimes | `ui-builder` | `gpt-6.2-sol` | high |
| 6.3 | Separate project I/O, workflows and recovery | `ui-builder` | `gpt-6.2-sol` | high |
| 6.4 | Coordinate timers, cancellation and pending runs | `ui-builder` | `gpt-6.2-sol` | high |
| 6.5 | Target panel refreshes and verify native behavior | `ui-builder` | `gpt-6.2-sol` | high |
| 6.6 | Evaluate background recovery writes and ordering | `ui-builder` | `gpt-6.2-sol` | high |
| 7.1 | Extract trusted registration and runtime discovery | `domain-builder` | `gpt-6.2-sol` | medium |
| 7.2 | Separate built-in operations and host registration | `domain-builder` | `gpt-6.2-sol` | medium |
| 7.2 | Adapt desktop startup if needed | `ui-builder` | `gpt-6.2-sol` | medium |
| 7.3 | Inspect dependencies and verify exported CMake targets | Primary | `gpt-6.2-sol` | medium |
| 7.4 | Coordinate moves, build mappings and documentation | Primary | `gpt-6.2-sol` | medium |
| 7.4 | Move assigned domain and runtime files | `domain-builder` | `gpt-6.2-sol` | medium |
| 7.4 | Move assigned workspace and desktop files | `ui-builder` | `gpt-6.2-sol` | medium |
| 8.1 | Measure Python startup and import costs | `domain-builder` | `gpt-6.3-astra` | high |
| 8.1 | Measure image transport and parallel workloads | `domain-builder` | `gpt-6.3-astra` | high |
| 8.2 | Evaluate process, pool and transport alternatives | `domain-builder` | `gpt-6.3-astra` | high |
| 8.3 | Implement and verify a measured optimization if warranted | `domain-builder` | `gpt-6.3-astra` | high |

### Parallel schedule

Each row is a group of assignments. Start A and B together once the prerequisite is integrated. An arrow means **finish and verify the preceding item first**. When the same ID appears in both columns, the two workers share one acceptance check. Use the role listed under each phase for the assigned files.

| Start after | Work A | Work B | Before moving on |
| --- | --- | --- | --- |
| 0.1 and 0.2 | **1.1** Save and reopen. Own `workspaceData.cpp` and `tests/core/`. | **1.2a** Check settled numbers. Own `internal.cpp`, `runner.cpp` and `tests/test_python_host.py`. | Once A releases `tests/core/`, assign the cache regression for 1.2a there. Verify both fixes before 1.2b. |
| 1.1 and 1.2a | **1.2b → 1.3a → 1.3b** Serialize the registry, runner and core test edits. | A `ui-builder` can trace cache merging and cancellation for 1.3c read-only. | Agree on the cache policy and its callable interface before splitting 1.3c. |
| 1.3b and agreed cache policy | **1.3c** Flow cache policy and `tests/core/` | **1.3c** Workspace cache merge and `tests/workspace.cpp` | Integrate both halves together. Verify the bound and reuse after supersession, then complete **2.1**. |
| 2.1 and agreed reference types | **2.2** Graph views in `graphData.*` and round trips in `tests/core/` | **2.3** Descriptor resolution in `stepRegistry.*` and host cases in `tests/test_python_host.py` | Integrate the shared types. Complete **2.4 → 3.1 → 3.2 → 3.3** in order. |
| 3.3 | **4.1 → 4.2** Flow compilation, plan lifetime and core tests | **6.1 → 6.2 → 6.3** Workspace widget transactions, history, file handling and workspace tests | Agree on immutable plan ownership, invalidation and registry lifetime. Give the workspace widget worker exclusive access to `workspaceExecution.cpp` for **4.3**. |
| 4.2, 6.3 and agreed plan interface | **4.3** Engine reuse and core tests | **4.3** Workspace widget reuse and workspace tests | Verify cancellation, graph switching and context changes together before starting 6.4. |
| Integrated 4.3 | **5.1 → 5.2 → 5.3 → 5.4 → 5.5 → 5.6** One owner at a time for `runner.cpp` and core tests | **6.4 → 6.5 → 6.6** One owner at a time for workspace state, UI and workspace tests | Verify both tracks together through the public widget, including previews, cancellation and shutdown. |
| Phases 5 and 6 | **7.1 → 7.2** Runtime and demo registration | Primary can inspect the installed target dependencies for 7.3 read-only. | Complete **7.3 → 7.4** after registration changes settle. Finish source moves before assigning work by path again. |
| Phase 7 | **8.1** Measure worker startup and imports. | **8.1** Measure image transport and parallel workloads. | Prepare probes concurrently and time them separately on the same kit. Compare in **8.2**, then proceed to **8.3** only if justified. |

### Integrating parallel work

1. **Before dispatch**, give all workers the same starting commit. Specify each worker's task ID, role, [model and reasoning effort](#model-and-reasoning-by-task), exclusive paths, acceptance checks and agreed interfaces. Give shared headers, fixtures and test files a single writer. The primary owns CMake, documentation and Git operations. If a task needs another worker's file, report the dependency to the primary and hand it over explicitly.
2. **During edits**, use the shared checkout and preserve other workers' changes. Coordinate the failing tests before applying the fixes. Reserve the shared build and install directories for one command sequence at a time. Use separate isolated desktop profiles and serialize desktop automation. Measure 0.3 against verified baseline binaries while the machine is idle.
3. **At integration**, collect each worker's changed paths, commands, failing and passing evidence, and gaps. Let edits settle before building the combined tree. Give `change-reviewer` a stable diff and the starting commit for read-only review. Recheck any fixes and run the [required verification](#verification).
4. **Before the next assignment**, the primary marks a shared task complete only after both parts pass together. Record the integrated commit and next work in [Resume](#resume), follow the repository Git workflow and give dependent workers the new baseline.

### Phase 0 — Establish a repeatable baseline

Primary owns the record. Use the [Windows build instructions](../README.md#build-and-launch-on-windows) and the [installed checks](verification.md#reproduce-the-checks).

- [x] **0.1** Review and commit the pending runner and desktop work. Confirm the application baseline and clean tree.
- [x] **0.2** Build Release, run full CTest, install into a fresh prefix and exercise the desktop, Python SDK and external Qt host. Record the results below.
- [x] **0.3** Capture timings before changing each affected subsystem. Record the commit, kit, graph, warm-up, sample count and results. Compare equivalent workloads on the same machine.

| Workload | What to measure |
| --- | --- |
| Linear graphs of 2, 32 and 64 native nodes | Time for `validate()` alone. Repeat 20 calls per sample and report several sample means. |
| Independent branches, repeated runs and embedded components | Planning time, dispatch time, cache hits, operation counts and total run time |
| Python steps and the image demo | Startup, imports, JSON transfer, peak memory and step duration |
| Selection, pan, zoom, parameter edits and large projects | Validation count, UI latency, save time and recovery time |

The initial Release probe measured about 0.08–0.11 ms, 10–16 ms and 77–112 ms respectively for the three chain sizes. These local observations are a starting point for phase 3. Keep timing targets out of correctness tests.

### Phase 1 — Correct the three reproduced failures

Assign Flow and file work to `domain-builder` and workspace changes to `ui-builder`. Use the `core` suite plus the entry-point checks below. Start with a regression that fails on the affected baseline, then fix only that behavior.

#### 1.1 — Guarantee readable saves

- [x] **1.1** Own [workspaceData.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/persistence/workspaceData.cpp) and [tests/core/](https://github.com/trinamntn08/SmartFlow-Sandbox/tree/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tests/core). Keep the existing file API. Use a temporary directory for the tests.

1. Reproduce the failure with a valid compact project 128 bytes below 16 MiB. Pad an unknown metadata field in memory. In the original probe, saving the same project expanded 16,777,088 bytes to 16,778,534 bytes and reopening failed.
2. Share one byte limit between reading and writing. Check the actual UTF-8 bytes that will be written. If indentation alone exceeds the limit, try compact JSON. If the compact form is too large, report the error before replacing the destination.
3. Keep `QSaveFile` atomic replacement. Cover the exact limit, an oversized compact document, multibyte text and a pre-existing valid destination. Compare parsed content after reopening and the original bytes after a rejected write.
4. Verify recovery through the `workspace` suite. A failed write must leave the last successful revision usable. Assign any workspace-side correction separately to `ui-builder`.

**Done when** every successful write in the boundary cases reopens with equivalent data and a failed save preserves the prior file.

#### 1.2 — Validate settled output values

- [x] **1.2a** In [test_python_host.py](../tests/test_python_host.py), register a Python producer declaring `number@1` and returning `"seven"`. Connect it to the native multiplier, which originally reported success with `0`. In [internal.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/internal.cpp) and [runner.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/execution/runner.cpp), validate settled values by port before forwarding or caching them, including cache hits. Identify the producer and port, skip its consumers and let independent branches finish. Once 1.1 releases `tests/core/`, cover invalid cached values there. The Python runner executes without a cache.
- [x] **1.2b** Coordinate schema validators with [stepRegistry.h](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/stepRegistry.h). Cover single and multiple outputs, known numeric and image schemas, host-defined validators and existing opaque schemas. Reuse image checks in the demo layer to keep Flow independent of Qt GUI. Exercise the Python boundary in [test_python_host.py](../tests/test_python_host.py). Preserve partial previews and exposed component aliases.

#### 1.3 — Make cache identity match the invocation

- [x] **1.3a** In [runner.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/execution/runner.cpp), share one cache between two registries with the same IDs and versions, an omitted parameter and defaults of 7 then 9. The second run previously reused 7. Compute effective parameters before lookup. Test that the second result is 9 and an equivalent repeat reuses it.
- [x] **1.3b** Define how a host identifies a changed implementation. Cover version changes, context changes, explicit overrides, per-step component reuse and outputs whose declarations change. Only settled successes enter the cache. Record the identity rules in [integration.md](integration.md).
- [x] **1.3c** Centralize the 256-entry capacity and eviction policy used by Flow and [workspaceExecution.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/workspace/workspaceExecution.cpp). The primary coordinates the two owners. Verify reuse of completed steps after cancellation or supersession and the bound after merging caches.

### Phase 2 — Introduce typed domain models incrementally

Assign this phase to `domain-builder`. Start in [graphData](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/graphData.h), [stepRegistry](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/stepRegistry.h) and [component](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/component.h). Run `core` and the installed host checks for any public surface changes.

- [x] **2.1** Introduce private representations for node IDs, port endpoints, edges and versioned step type and algorithm references. Migrate one lookup or traversal and compare results with the existing helpers.
- [x] **2.2** Build typed node and graph views. Keep the original JSON available for lossless serialization. Round-trip both fixtures, unavailable steps, embedded definitions and unknown keys in a multi-graph project.
- [x] **2.3** Resolve port declarations, parameter defaults and bounds, algorithm descriptors and execution policies centrally. Exercise single and multiple outputs and optional inputs.
- [x] **2.4** Migrate remaining graph consumers one at a time through adapters. Retain the existing `Project`, `WorkspaceData` and `Component` entry points. Confirm rejected replacements preserve the previous model.

### Phase 3 — Index validation and avoid repeated work

Assign 3.1–3.2 to `domain-builder` and 3.3 to `ui-builder`. Use `core` and `workspace`.

- [x] **3.1** Index nodes, incoming and outgoing edges, producers, consumers and connected ports once per graph. In [validation.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/validation.cpp), use a graph-wide cycle pass for full validation. Keep `wireIssue()` for proposed connections, including replacement wires.
- [x] **3.2** Separate structural, registration, connection, parameter and component checks. Preserve diagnostic text and scopes at the public boundary. Cover duplicates, cycles through instances, missing ports, invalid controls and unavailable implementations.
- [x] **3.3** Reuse validation by graph and registry revision in [the workspace UI](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/workspace/ui/workspaceUi.cpp) and [workspaceExecution.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/workspace/workspaceExecution.cpp). Verify selection, zoom, pan and panel changes skip validation, and semantic edits invalidate it. Remeasure 0.3. The proposed goal is under 10 ms for the 64-node chain.

### Phase 4 — Compile a reusable execution plan

Assign the engine to `domain-builder` and workspace widget reuse to `ui-builder`. Begin in [runner.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/execution/runner.cpp), [validation.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/validation.cpp) and [component.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/component.cpp).

- [x] **4.1** Compile a graph into immutable step descriptions. Validate, apply component controls, flatten once, resolve operations and defaults, then map dependencies, ports, resource policies and scopes. Invalid graphs return diagnostics before invoking any callback.
- [x] **4.2** Separate plan lifetime from run state. Retain a valid registry snapshot or owned callables throughout execution. Keep the graph-based `execute()` entry point as an adapter. Compare results and diagnostics, excluding variable IDs and timings. Verify sequential order and the dependency constraints on parallel runs.
- [x] **4.3** Reuse the plan across runs. Rebuild on topology, parameter, component or registration changes. View edits reuse it. Supply context and thread budget per run, and verify changed context still invalidates affected results. Test reuse during cancellation and graph switching.

### Phase 5 — Decompose execution one responsibility at a time

Assign this phase to `domain-builder`. Work from [runner.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/execution/runner.cpp) and [runnerReport.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/execution/runnerReport.cpp). Run `core` after each extraction and verify progress and cancellation through `workspace` and `python-host`.

- [x] **5.1** Extract lookup, insertion and eviction using the policy from 1.3. Verify identical reuse and failure behavior.
- [x] **5.2** Extend the existing report builder to own snapshots, timings, diagnostics and component projection. Compare intermediate and terminal reports, including unsettled component outputs.
- [x] **5.3** Move mutable step states, the event queue and stop handling into one execution session per run. Verify separate runs of one plan cannot share transient state.
- [x] **5.4** Extract provisional value propagation. Test retraction, failed previews, downstream aliases and final inputs.
- [x] **5.5** Extract readiness and scheduling. Test sequential order, parallel budgets, reentrancy, exclusive resources, failure isolation and observer thread affinity.
- [x] **5.6** Consolidate cancellation, joining workers and cleanup. Exercise exceptions and shutdown with work in flight. Leave `execute()` responsible for coordinating compilation and a session.

### Phase 6 — Clarify workspace ownership

Assign this phase to `ui-builder`. Start from [WorkspaceState](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/workspace/workspaceState.h) and [the widget's signal connections](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/workspace/ui/workflowWorkspaceWidget.cpp). Verify each change through `workspace` and the affected native journey.

- [x] **6.1** In [workspaceEditing.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/workspace/workspaceEditing.cpp), encapsulate project, active graph and view mutations. Prepare and validate the replacement before publishing a single accepted edit. Verify a refused edit emits no document change.
- [x] **6.2** Encapsulate per-graph history. Test switching, document replacement, component collapse and expansion, Use mode controls and discarded drafts.
- [x] **6.3** Separate explicit project I/O, named workflows and recovery in [workspaceFiles.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/workspace/workspaceFiles.cpp). Preserve startup order, legacy migration, atomic writes, stale-window refusal and memory-only hosts.
- [x] **6.4** Encapsulate run generations, timers, pending requests and cache merging in [workspaceExecution.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/workspace/workspaceExecution.cpp). Test live edits, queued manual runs, cancellation and widget destruction.
- [x] **6.5** Route selection, viewport, document and progress changes to the affected panels through the view interface. Verify focus, undo, menus, Viewer and Gantt updates in the native app.
- [x] **6.6** Evaluate background recovery writes using 0.3. If warranted, specify ordering, revision checks, failure reporting and close-time flushing before implementing them.

### Phase 7 — Separate runtime, SDK and demo dependencies

Assign runtime code to `domain-builder`. The primary owns [CMake](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/CMakeLists.txt), packaging and integration. Run the full installed checks.

- [x] **7.1** Extract trusted Python registration and runtime discovery from [demo.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/app/demo/demo.cpp). Exercise [runner requests](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/app/runner/runnerRequest.cpp) with bundled and external interpreters.
- [x] **7.2** Choose built-in operations at application startup. Preserve the desktop examples, CLI defaults and host precedence for image step types. Verify a headless C++ host can register its own operation with Flow alone.
- [x] **7.3** Enforce dependency direction in build targets. Keep `SmartFlow::Flow` and `SmartFlow::WorkflowWorkspaceWidget` consumable from a fresh install. Check public headers, both host examples and the native app.
- [x] **7.4** Move files only where the established boundaries justify it. The proposed source groups are domain, execution, runtime, persistence, workspace and application entry points. Update header mappings, ownership guidance and navigation links together.

### Phase 8 — Measure Python scalability before selecting an optimization

Assign this phase to `domain-builder`. Start with [pythonOperation.cpp](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/flow/pythonOperation.cpp), [worker.py](../python/smartflow/worker.py) and the [Python SDK](../python/smartflow/__init__.py).

- [x] **8.1** Separate process startup, imports, serialization, payload transfer and operation time. Measure repeated short steps, the image demo and parallel workers against phase 0.
- [x] **8.2** Compare the existing process per invocation with persistent workers or a worker pool if startup dominates. Evaluate shared memory if payload transfer dominates. Record throughput, latency, memory, complexity and the chosen approach. Retaining the existing worker is a valid outcome.
- [x] **8.3** Only pursue an optimization with a demonstrated benefit. Verify state reset, updated modules, worker crashes, cancellation, trusted registration, UTF-8 payloads, preview order and shutdown. Repeat the same measurements and installed checks.

## Verification

Use the [Release build commands](../README.md#build-and-launch-on-windows). Run the relevant focused suite during development and `ctest --test-dir build -C Release --output-on-failure` before completing each application change. For workspace widget work, use an isolated `SMARTFLOW_TEST_DATA_DIR`. For public API, packaging or host changes, repeat the [installed checks](verification.md#reproduce-the-checks) and [external Qt host verification](integration.md#embed-the-workspace-widget-in-a-qt-application). Review staged and unstaged diffs and whitespace. Record any unavailable checks.

### Local measurements

All measurements use Windows x64 Release, MSVC 19.37 and Qt 6.11.1. The baseline uses the retained fresh installation of `b388e9d`. Timings are local observations in milliseconds.

| Native action | Baseline median | Method |
| --- | ---: | --- |
| Select | 20.2 | Number project, synchronous Windows input handlers, 3 warm-ups then 10 samples. |
| Commit factor | 21.7 | Same counts, alternating 3 and 4. Includes automation overhead. |
| Restore to visible canvas | 757.11 | 64 independent sources, one warm-up then five samples. Includes process launch and UI Automation. |

The initial selection and factor probes checked saved values. The first pan and zoom probes timed message delivery but a rerun showed that delivery did not reliably change the viewport. Those samples have been withdrawn. The baseline refresh path calls `validate` once per accepted edit by inspection. These measurements do not isolate disk or paint time.

The [native Qt host](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tools/measure-workspace/README.md) replaces the Windows input timings for comparisons. It checks the resulting field, signal count and recovery revision on every file-backed edit. The baseline used a visible 1080 × 720 workspace widget and the number project with a native multiplier. Small edits used three warm-ups and ten samples. Large edits used 64 independent sources, a 36,432-byte file, one warm-up and five samples.

| Median ms | Initial probe | Committed probe on baseline | Phase 3 | Final |
| --- | ---: | ---: | ---: | ---: |
| Selection / zoom / pan | 10.540 / 8.477 / 8.451 | 10.315 / 6.065 / 5.748 | 10.832 / 6.175 / 6.186 | 8.434 / 5.749 / 5.459 |
| Column divider / commit factor | 8.320 / 13.424 | 6.115 / 10.854 | 6.775 / 13.332 | 6.207 / 10.652 |
| Large pan with recovery / memory only | 12.224 / 3.618 | 10.014 / 2.262 | 9.008 / 1.167 | 8.197 / 1.326 |
| Standalone write / in-process restore to exposed canvas | 3.133 / 93.075 | 2.538 / 66.350 | 2.830 / 64.541 | 2.444 / 64.626 |

The [headless probe](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tools/measure-flow/README.md) ran on a Ryzen 5 5500U. Each chain had a native constant and native multipliers. After one warm-up, the three means of 20 validations each were 0.130 / 0.152 / 0.142 ms for two nodes, 17.074 / 16.064 / 16.152 ms for 32, and 89.982 / 79.324 / 76.027 ms for 64.

Execution medians use five samples after one warm-up per variant. Planning includes the first observer snapshot. Dispatch measures the gap to the first callback. Parallel execution used four threads. Both component multipliers used native callbacks. Each empty run invoked all steps and each primed run reused all steps. The groups ran in order, so timing drift limits comparisons.

After indexing and workspace widget validation reuse, the 64-node chain met the 10 ms target. On the same kit, the three means were 0.099 / 0.093 / 0.067 ms for two nodes, 0.949 / 0.940 / 0.992 ms for 32, and 1.742 / 1.790 / 1.638 ms for 64.

The Phase 3 workspace widget probes showed a smaller benefit. The median large pan fell by about 1 ms with and without recovery. Small edits were flat or slower in this sample, particularly the factor edit. These paths include UI refreshes and persistence. The 64-node pan uses independent sources, while the validation probe uses a chain.

The final native samples placed a file-backed 64-node pan at 8.20 ms against 10.01 ms on the committed baseline probe. Smaller edits varied between runs.

Final verification repeated the same headless workloads. On the same kit, the three means were 0.061 / 0.057 / 0.067 ms for two nodes, 0.877 / 0.874 / 0.892 ms for 32, and 1.820 / 1.869 / 1.874 ms for 64.

| Baseline workload | Plan | Dispatch | Total | Primed plan | Primed total | Primed hits |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four chains of eight, sequential | 3.665 | 0.022 | 4.873 | 6.687 | 7.816 | 32 |
| Four chains of eight, parallel | 4.191 | 1.987 | 33.026 | 5.054 | 6.345 | 32 |
| Scale twice component | 1.120 | 0.063 | 1.485 | 0.671 | 0.821 | 3 |

The [Windows Python probe](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tools/measure-python/README.md) used CPython 3.13.14 with bundled 3.10.5 workers, two warm-ups and nine measured rounds. Medians use independent samples, so stage times need not sum to end-to-end times. Entry took 57.68 ms, standard imports 388.74 ms, SDK import 57.71 ms, worker load 1.86 ms, registered module load 2.23 ms and a short addition 0.0033 ms. Harness JSON encode/decode took 0.005 / 0.005 ms for 71 bytes and 0.208 / 0.061 ms for a 45,269-byte sample image request (100 per sample). Raw pipe echoes took 0.064 and 0.219 ms.

| Baseline case | Wall ms | Median node ms | Peak working set MiB |
| --- | ---: | ---: | ---: |
| Direct worker, short / image | 428.82 / 479.33 | n/a | 19.56 / 19.60 |
| CLI short / Python image echo | 533.14 / 568.33 | 500.96 / 531.89 | 13.32 / 13.32 |
| Native image demo, 768 x 480 | 176.69 | 32.77 | 20.09 |
| Eight short steps, 1 / 2 / 4 threads | 3678.72 / 2571.17 / 1515.15 | 460.61 / 622.19 / 739.37 | 13.34 / 13.64 / 13.79 |
| Four 100 ms steps, 1 / 2 / 4 threads | 2462.53 / 1297.64 / 876.49 | 576.73 / 627.24 / 830.50 | 13.32 / 13.59 / 13.70 |

Peak memory covers the directly measured process only. The CLI rows exclude child processes.

### Compiling once and running repeatedly

The final installed [Flow probe](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tools/measure-flow/README.md) alternated the graph adapter and a retained plan for each workload. Both used the same observer, with one warm-up and five samples per series. The first pair measures time to the first report with an empty result cache. The next pairs measure total time. Each pair shows **compile each run / reuse plan** in ms. The primed variants reused all 32 or 3 step results.

| Workload | First report | Empty cache | Primed cache |
| --- | ---: | ---: | ---: |
| Four chains of eight, sequential | 0.875 / 0.078 | 1.910 / 1.141 | 2.535 / 0.882 |
| Four chains of eight, parallel | 1.429 / 0.085 | 33.237 / 30.104 | 1.445 / 0.722 |
| Scale twice component | 0.435 / 0.019 | 0.612 / 0.180 | 0.859 / 0.142 |

### Recovery decision after the workspace changes

Five runs of the native Qt probe on the Phase 6 build produced 25 observations per large action with the same 36,432-byte file. Each small action had 50 observations. The table shows milliseconds through the change signal. The 95th percentile uses the nearest rank.

| Action | Median | 95th percentile | Maximum |
| --- | ---: | ---: | ---: |
| Pan, 64 sources with recovery | 10.678 | 12.682 | 22.864 |
| Pan, 64 sources in memory | 2.297 | 2.715 | 2.804 |
| Standalone atomic write | 2.949 | 3.249 | 3.478 |
| Select / commit factor | 13.406 / 14.860 | 17.193 / 18.607 | 18.487 / 20.502 |
| Zoom / pan | 6.302 / 6.438 | 8.428 / 8.420 | 12.319 / 22.393 |

Keep synchronous recovery. The file-backed pan cost about 8.4 ms more at the median, close to the baseline gap of 7.8 ms. A standalone write took about 3 ms. Locking, checking the previous file and preparing the new revision contribute to the full path. The probe showed occasional slower edits, including selection and factor commits. It did not establish a general end-to-end speedup or measure paint latency. Background writes would change when a host can read the saved edit and when the UI can report refusal. The sample covers one local disk and modest projects. Revisit this decision if larger working files or slower storage produce repeated stalls. A background implementation would need a single ordered writer, immutable pending snapshots, under-lock identity checks, revision advancement only on commit, UI-thread error reporting and a final flush and join on close.

### Python worker decision

The [same harness](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tools/measure-python/README.md) measured the installed Phase 7 build (`f64a229`) and final reviewed worker (`badf4a7`) on the baseline kit, one case at a time. All runs used CPython 3.13.14 for the harness and 3.10.5 for the worker. Values are medians in milliseconds unless noted, with two warm-ups and nine measured rounds. Wall times include process exit. The separate stage medians do not add up to a single run.

| Windows worker benchmark | Baseline | Phase 7 | Final |
| --- | ---: | ---: | ---: |
| Launch to script entry | 57.68 | 40.19 | 30.50 |
| Standard imports / SDK import | 388.74 / 57.71 | 250.98 / 40.34 | 31.48 / 7.27 |
| Load worker / registered module | 1.86 / 2.23 | 1.42 / 1.92 | 1.66 / 0.93 |
| Addition body | 0.0033 | 0.0029 | 0.0014 |
| Short JSON encode / decode / pipe echo | 0.005 / 0.005 / 0.064 | 0.005 / 0.004 / 0.059 | 0.003 / 0.003 / 0.043 |
| Image JSON encode / decode / pipe echo | 0.208 / 0.061 / 0.219 | 0.180 / 0.038 / 0.112 | 0.148 / 0.036 / 0.111 |
| Direct worker, short / image | 428.82 / 479.33 | 333.93 / 331.91 | 80.32 / 81.21 |
| Direct worker peak MiB, short / image | 19.56 / 19.60 | 19.67 / 19.64 | 13.72 / 13.84 |
| CLI short / image echo | 533.14 / 568.33 | 398.95 / 408.36 | 129.88 / 140.49 |
| Native contours | 176.69 | 151.58 | 154.69 |
| Eight short steps, 1 / 2 / 4 threads | 3678.72 / 2571.17 / 1515.15 | 2960.29 / 1838.95 / 1231.14 | 839.52 / 558.16 / 398.55 |
| Eight short steps, steps per second | 2.17 / 3.11 / 5.28 | 2.70 / 4.35 / 6.50 | 9.53 / 14.33 / 20.07 |
| Four 100 ms steps, 1 / 2 / 4 threads | 2462.53 / 1297.64 / 876.49 | 1973.47 / 1130.51 / 727.80 | 873.12 / 498.12 / 308.18 |
| Four 100 ms steps, steps per second | 1.62 / 3.08 / 4.56 | 2.03 / 3.54 / 5.50 | 4.58 / 8.03 / 12.98 |

The worker, SDK and source-only standard library were unchanged between the baseline and Phase 7. Direct short worker samples ranged from 373 to 1,097 ms at baseline and 320 to 492 ms at Phase 7. Machine variability limits comparisons across runs. Four workers raised Phase 7 throughput by 2.40 times on short tasks and 2.71 times on paced tasks. Median short node time rose from 362 to 584 ms. Peak working sets describe one process. The CLI's 13.38 to 13.83 MiB for eight short tasks excludes the children.

**Keep JSON and pipes.** The 45,269-byte request carries a 768 × 480 PNG. Each harness serialization stage and raw round trip took under 0.2 ms in Phase 7. The CLI also validates image outputs by decoding the PNG, so the end-to-end difference from a short operation cannot isolate transport. This sample gives little reason to introduce shared memory, handle transfer and cleanup on crash or cancellation. Recheck with representative larger payloads before generalizing.

**Precompile the private standard library and start a fresh process for every operation.** A separate comparison alternated source-only and bytecode ZIPs in each round. The prototype kept all sources and added 625 compressed bytecode entries from the same interpreter, with relative filenames and unchecked source hashes. The archive grew from 6,012,885 to 9,299,250 bytes. Standard import time fell from 250.37 to 32.13 ms. SDK import fell from 38.15 to 7.16 ms.

Each sample sent eight sequential 71-byte requests directly to the worker. We checked each response and process exit. Two warm-ups preceded nine measured rounds. Batch wall times include shutdown. Single fresh timings include exit, while resident latency ends at the response. The last column gives the median peak working set of individual children.

| Worker experiment | Batch ms | Steps/s | First ms | Later median ms | MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| Fresh, source only | 2740.94 | 2.92 | 334.36 | 340.21 | 19.65 |
| Fresh, precompiled | 658.40 | 12.15 | 82.71 | 81.65 | 13.56 |
| Resident, source only | 345.11 | 23.18 | 323.41 | 1.95 | 19.82 |
| Resident, precompiled | 99.30 | 80.56 | 76.63 | 1.90 | 13.39 |

The resident prototype called `worker.main()` in a JSON-lines loop, restoring the module search path and removing the registered module between calls. It retained dependencies, environment changes and other interpreter state. It did not implement crash recovery, cancellation, pool management or Qt integration. Its higher throughput for tiny operations comes with a changed lifetime model. Precompilation alone improved fresh-worker throughput by 4.16 times in this comparison. It preserves process isolation, lets cancellation terminate a single operation, and requires no new transport or long-lived service.

**Installed result.** With precompilation and the reviewed source loader, the eight-step sequential workload took 840 ms versus 2,960 ms before packaging changes. At four threads it took 399 ms versus 1,231 ms. The native image path was roughly flat at 155 versus 152 ms. The final archive contained 644 original files and 625 bytecode entries and occupied 9,299,214 bytes. The SDK and user operations stay outside the archive. The packaged interpreter was 3.10.5. External host environments supply their own standard library.

### Application baseline at `b388e9d`

| Check | Result and evidence |
| --- | --- |
| Windows x64 Release build and full CTest | MSVC 19.37, Qt 6.11.1. All four suites passed in 28.27 s. |
| Fresh install under `build/refactor-baseline/install` | Nine Python host tests passed with each of the system and bundled interpreters. The example returned source 7 and offset 12. |
| Installed `smartflow-run` | Three valid scheduling requests returned 21. Six invalid requests exited with code 2 and diagnostics on stderr. |
| External Qt host | Configured against the fresh install, built in Release and exited with code 0 under `--verify`. |
| Installed desktop via [desktop.py](../tests/desktop.py) | Result 21, zoom 53%, dividers 59/60, inspector swap, close, reopen and rerun passed. Local captures are in `build/refactor-baseline/desktop`. |

### Integrated checkpoints

The branch started clean at `5f0755b`. Only this roadmap differed from the application baseline. The primary owns integration, build changes, this handoff and publication. Implementation and review follow the assignment tables above. Each row records a Release build and independent review unless otherwise stated.

| Tasks | Commit | Verification and decisions |
| --- | --- | --- |
| 1.1, 1.2a | `a4b9a24` | Red near-limit reopen and Python seven → 0 in both modes. All four CTest suites passed in 30.78 s including exact and oversize UTF-8 saves, cache repair and stale recovery. |
| 0.3, 1.2b | `be3cd64` | Baseline probes above. Registered validators and oversized recovery retry passed all four suites in 29.67 s. Fixed warning loss on Open and Import after review. Fresh install passed 11 tests on each Python, example 7/12 and Qt host. Native warning, unchanged bytes, retry and reopen to 35. |
| 1.3a, 1.3b, 1.3c | `91ceae2` | Shared cache reproduced stale 7 instead of 9. Both targeted core checks passed. Review caught a 64-bit version alias, fixed and retested. Full CTest 4/4 in 32.41 s. Native desktop passed 21, 53%, dividers, panel swap and reopen on retry after a panel selection timeout. |
| 2.1 | `dac75ad` | Typed references, edge parsing and first-match lookup passed core and all four CTest suites in 30.18 s. Rebuilt and ran the state-checked native measurement host against the original install. |
| 2.2, 2.3 | `ed9b32a` | Ordered graph views, raw JSON round trips and typed descriptors passed all four suites in 33.52 s after separating saved JSON from default view initialization. Python checks cover optional ports, versioned parameter bounds and scheduling policies. |
| 2.4 | `8c7caf3` | Migrated graph consumers, preserved failed replacement and full component versions in Flow. All four suites passed in 35.69 s. A fresh install matched baseline reports for 79 CLI cases including cyclic and malformed graphs. |
| 3.1, 3.2 | `a3358db` | Indexed edges and scoped checks passed focused core, both wide-version widget cases, all four suites in 37.49 s and 79 baseline CLI comparisons. Native menu, confirmation, update from 2147483648 to 2147483650, library removal and recovery retained the embedded version. Public int APIs are unchanged. |
| 3.3 | `bdd82ba` | Fixed-registry validation reuse passed focused workspace and all four suites in 35.89 s. Review corrected the label-based test and JSON type comparisons. All 162 CLI reports matched. After another popup click timeout, the native test opened the list by mouse and selected by keyboard, verified focus and restored geometry twice. Measurements above. |
| 4.1, 4.2 | `8bfdda6` | Compiled plans own the registry snapshot, validated declarations and flattened steps. Core passed after both changes, including replacing the last handle during observation. Joint verification with 6.1–6.3 passed all four suites in 34.99 s, 162 report comparisons, 12 tests on each Python, example 7/12, 11 standalone headers, plan snippet and Qt host. Paired timings above. |
| 6.1, 6.2, 6.3 | `ed927c9` | Workspace passed after each extraction and both review fixes. Reproduced missing signals in nested Use mode, and silent overwrite of external versionless and unreadable files. Full checks shared with 4.1–4.2. Native edit, per-graph undo, explicit save/open, restart, stale warnings, oversized retry to 35 and named reload passed. The named menu needed a retry after an automation timeout. |
| 4.3 | `583aa38` | One plan per workspace widget worker handoff. Focused core and workspace passed, including concurrent runs. A temporary Release build logged seven preparations and four compilations (first run, parameter edit, two switches). Full CTest 4/4 in 35.77 s, 162 reports, installed Python 12/12 on both, examples, headers, CLI and Qt host passed. Native Cancel, live 9 to 27, graph switch and close in flight passed. Workspace widget timers start after compilation. |
| 5.1, 5.2, 5.3 | `1edd58d` | Core passed after each extraction in 2.31, 2.23 and 2.29 s. Joint CTest with 6.4 passed 4/4 in 35.38 s. All 162 CLI reports and 100 sequential observer and terminal snapshots matched baseline outside IDs and timings. Snapshot probe used progress, previews, cache hits, failures and cancellation in a component and two chains. |
| 6.4 | `ec301c2` | Execution coordinator owns the active job, timer, pending requests and both caches. Release workspace passed in 22.09 s, including reentrant failure diagnostics, pending manual runs and destruction. Integrated checks above. Installed desktop passed layout and restart, cancellation, live rerun, graph switch and close in flight. |
| 5.4, 5.5, 5.6 | `30a4ef5` | Core passed after each extraction and review fix. Reproduced stale derived previews under resource contention and swallowed sequential observer exceptions. Fixed both. Verified shutdown on a throwing observer with two active workers. Joint CTest 4/4 in 41.00 s, 100 snapshots and 162 CLI reports matched. Native cancellation, rerun, switch and close in flight passed. |
| 6.5, 6.6 | `2523e9c` | Workspace passed twice, including 10 focused checks. Fixed Enter moving focus to File, preserved local and graph undo, and synchronized menu checks and Gantt keyboard selection. Native Factor continued to 45 after Enter and undo/redo. Viewer 28 to 21, Gantt bars, menus, panel layout and recovery passed. Retain synchronous recovery per measurements above. |
| 7.1, 7.2 | `a1f9626` | Release CTest 4/4 in 45.91 s. Both installed interpreters passed 13 host tests each, including verified worker paths and image override precedence. Native layout, restart and rerun, external Qt host, custom native callbacks linked to Flow alone, Python example and 162 CLI comparisons passed. |
| 7.3 | `b9f6592` | A Flow-only host failed to configure without Widgets before the export split. It now builds and runs without Gui, Widgets or Concurrent. Verified required, optional, repeated and unsupported components, all 11 headers, snippet, Qt host, both Python suites (13 each), example, 162 reports and native layout, restart, cancellation and graph switch. Joint CTest 4/4 in 41.45 s. |
| 6.1, 6.4, 6.5 review | `7c9391a` | Reproduced host destruction during a signal (heap corruption), queued manual runs crossing graph, project and same-ID preset loads, and stale warnings disappearing on rerun. Regression tests passed with CTest 4/4 in 46.80 s. Native live edit displayed 28 while preserving the newer file and warning. Reloaded named value 17 after editing to 19. |
| 7.4 | `f64a229` | Grouped 23 files in execution and persistence. No code change beyond includes. Kept desktop, workspace and application paths in their existing groups. CTest 4/4 in 37.77 s, 162 reports, CLI options, installed Python 13/13 twice, example, native restart, both C++ hosts, package variants, 11 headers, snippet, agent and link checks passed. |
| 8.1, 8.2 | `b25166b` | Compared the same nine-sample Python workloads with baseline. Independent review recalculated medians and checked archive contents. Prototype precompilation reduced the median eight-call batch from 2741 to 658 ms. Retain per-operation workers and JSON, precompile only packaged standard-library sources. |
| 6.3, 6.5 final review | `60e04b9` | Reproduced missing restore warning on simultaneous library failure and after a context refresh. Workspace passed in 24.03 s and full CTest passed 4/4 in 38.43 s. Installed workspace widget kept the warning through result 21. Next edit saved recovery, cleared the warning and retained the original unreadable bytes. |
| 8.3 | `badf4a7` | Precompiled the private standard library and retained source. Reproduced stale timestamp bytecode and preloaded path collisions. Verified UTF-8 event order, source updates, isolation, crashes, cancellation and shutdown. CTest 4/4 in 40.56 s, both installed suites 18/18, host example, external Qt host, 162 reports and 100 snapshots passed. Installed number, image and running-job journeys passed. Timings above. |
| Portable scheduling follow-up | `0b5bd78` | [Windows SDK, WebAssembly and offline WebView verification](verification.md#portable-scheduling) |

### Final architecture review

Independent reviews covered the cumulative changes from `5f0755b`, the worker packaging and the final measurements. The reviews led to regression tests for direct callback destruction, queued runs crossing graph replacements, recovery warnings lost during a refresh, and Python module collisions. The fixes and their evidence are recorded above. The final review found no outstanding implementation defects. See the [architecture and code map](architecture.md), [host integration](integration.md) and [verification report](verification.md).

## Resume

M1 through M6 closed on 2026-12-13. `badf4a7` is the implementation checkpoint for those milestones and `31d7b0a` records their closeout. The December 16 implementation is at `5e67828`, with measurements and verification recorded at `8e54bf6`. [Current architecture](architecture.md) · [December 13 verification](verification.md#refactoring-verification-2026-12-13) · [December 16 follow-up](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/docs/agents/archive/workspace-follow-up.md)

The December 13 Python run used `build/road/release8/install`. The Flow and native workspace widget measurements for that review used `build/road/final/install` with byte-identical C++ binaries. These are local, ignored outputs. The measured choices retain synchronous recovery, fresh Python processes and JSON pipes.
