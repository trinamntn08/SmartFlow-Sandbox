# Workspace refactor follow-up

The December 16 follow-up started from `a178228`. Its application changes are in `5e67828`. It protects the native workspace widget and embedded Qt host during edits and run transitions, preserves saved version-1 graphs and their extensions, and keeps the Flow library independently consumable. The task IDs below match the implementation cards in the architecture review. [Current architecture](../../architecture.md)

## Completed changes

| Card | Outcome |
| --- | --- |
| T01 | Canvas and dialog callbacks finish local work before publishing edits. A direct host receiver can close the workspace widget without leaving the interaction to access deleted widgets. |
| T01b | Presets use the workspace widget's guarded workflow-loading command. Invalid presets leave the active document, recovery and run intact. |
| T01c | Edits that address duplicate node IDs refuse before changing the retained document. The graph remains inspectable and exportable. |
| T02 | The canvas, inspector and edit commands compare endpoints by node and port, and algorithms by ID and exact version. Connection annotations survive when the logical connection stays the same. |
| T03 | Replacing a document cancels an armed wire or captured gesture, including replacements that reuse the same IDs. |
| T04 | Normalization and edits preserve opaque fields beside valid node positions and viewport coordinates. Import bounds and orphan removal still apply. |
| T05 | Component expansion refuses unmapped wires before publishing changes. Successful expansion preserves edge and endpoint annotations. |
| T06 | Component collapse rejects a cycle through the proposed instance while keeping unrelated invalid branches available for repair. |
| T07 | Each native run uses one snapshot of its input context for operations, previews and cache identity. Observer changes to the caller's context take effect on a later run. |
| T08 | Removing an inactive graph changes the graph list while retaining the active run, diagnostic and workspace widget draft. |
| T09 | Workspace-load history restores the fields changed by the load. A shared layout field participates in undo or redo only while its current value matches the entry's expected value. |
| T10 | `lastRunInvalidated()` clears stale output on an equal reload, context change or restart. New work waits until every direct invalidation receiver has observed the cleared report. |
| T11 | Cancel clears delayed Live work and queued manual work. Future edits can schedule new Live work. Active workers keep their existing cooperative shutdown and cache handoff. |
| T12 | A named workflow enters the session library after its file-backed save succeeds. Graph export reports partial success when the graph was written and the optional naming step failed. |
| T13 | The workspace widget projects its nonvisual startup options into the private workspace state target, which compiles with Qt Core and Concurrent. |
| T14 | Editing chooses a starter graph. Private dock and run-settings modules own their respective controls, geometry and teardown. |
| T15 | Component updates require a higher compatible version. Named exact-width removal APIs address adjacent `qint64` versions and the original `int` signatures remain available. |
| T16 | The Viewer uses the declaration order of an instance's exposed ports to decide whether to offer its scalar output alongside images. A surviving output selection is retained. |
| T17 | Python instance construction takes independent copies of the component definition and nested exposed values. |
| T18 | Worker failures retain a bounded UTF-8 stderr tail or provide an exit status and code. Cancellation and subsequent invocations remain independent. |
| T19 | Desktop startup guards the Viewer until Qt adopts it. The guard destroys any Viewer left unparented by a failed constructor. |
| T20 | Reconfiguring the build to another interpreter assembles and publishes a complete matching runtime stage. |
| T21 | External Flow and native workspace widget probes measure event delivery, Gantt rebuilds and cancellation. |
| T22 | Flow helpers with no external callers were removed or localized. Projection measurements support retaining the existing compiled-plan handoff. |
| T23 | Invalid runner requests exit with status 2 and a diagnostic on stderr. Graph execution failures still return a JSON report. |
| T24 | The source checker validates include direction and the public export set. Installed consumers exercise the SDK independently of the source tree. |

## Verification

The Windows x64 Release checks use MSVC 19.37, Qt 6.11.1, external CPython 3.13.14 and bundled CPython 3.10.5. The full suite includes `core`, `workspace`, `python-host`, `cpp-headers` and `boundaries`.

- The native desktop journey verified result 21, zoom and pane changes, an Inspector swap, recovery after reopen and a successful rerun. Targeted Windows Qt cases exercised gesture resets, extension retention, failed-run retention and exact component versions.
- The nested-event regression verifies that a later invalidation receiver gets an empty report before any replacement progress or completion, including manual restart, equal reload, context edits and delayed Live work.
- A visible Windows host using the installed SDK and the production Viewer verified equal reload and context clearing, cancelled Live debounce, and keyboard switching between the contour image and count 3. The invalid-startup native check verified a modal diagnostic and exit status 1 from an isolated installation.
- The Release package passed 20 Python host tests under each interpreter and the Python host example returned source 7 and offset 12. The C++ consumer verified both exact-width and legacy component removal.
- The relocated CMake package passed seven discovery cases, including Flow-only, default and explicit widget discovery, optional widget discovery with and without Widgets, and rejection of missing required components. All 11 public headers compiled independently. Imported library and header paths stayed inside the relocated prefix. The Flow-only example returned 7 and the external Qt host passed `--verify`.
- Reconfiguring one scratch build through CPython 3.10, 3.13 and back to 3.10 retained one runtime at each step. Fresh installs matched all 625 and 539 source hashes with their bundled bytecode. Failure injection preserved the previous stage. Relocation also passed from a path containing spaces.
- The report comparator matched 162 stable CLI reports with the retained `a178228` installation.
- The final Release suite passed 5/5 in 46.04 seconds. A separate targeted run on the Windows Qt platform passed 10/10 cases for scheduling controls, nested invalidation and mixed component outputs.

See the [build instructions](../../../README.md#build-and-launch-on-windows), [verification commands](../../verification.md#reproduce-the-checks) and [host integration](../../integration.md) for reproduction.

## Measurements and decisions

The stress probes ran serially on a Ryzen 5 5500U with six cores and 12 logical processors. Flow ran seven samples for each combination of four workloads, two scheduling modes, and cold or primed caches. The probes checked per-branch preview order, preview withdrawal, terminal delivery, cancellation and propagation of observer exceptions. [Flow probe](../../../tools/measure-flow/README.md)

| Cold Flow workload | Sequential median and p95 | Parallel median and p95 | Largest outstanding preview count |
| --- | ---: | ---: | ---: |
| Direct | 1.22 and 1.26 ms | 4.58 and 5.02 ms | 61 |
| Helper-thread burst | 7.38 and 7.53 ms | 6.69 and 7.01 ms | 454 |
| Delayed observer | 4657 and 4935 ms | 99.90 and 117.46 ms | 320 |
| Scoped component burst | 40.27 and 41.00 ms | 31.45 and 33.49 ms | 490 |

Outstanding previews include submissions in flight before the downstream callback acknowledges them. The largest sampled process working set was 13,004 KiB. Median cancellation-to-return was 0.028 ms in Sequential and 13.01 ms in Parallel.

The native probe ran five cold and five primed samples per scheduling mode after a checked warm-up pair. It verified the settled output and 64 Gantt rows, and checked keyboard selection, pan and cancellation during a held producer. [Native workspace widget probe](../../../tools/measure-workspace/README.md)

| Native workload | Median run | Median Gantt rebuild to progress | p95 Gantt rebuild to progress |
| --- | ---: | ---: | ---: |
| Sequential cold | 871 ms | 3.16 ms | 5.21 ms |
| Sequential primed | 226 ms | 3.12 ms | 5.14 ms |
| Parallel cold | 396 ms | 3.38 ms | 4.93 ms |
| Parallel primed | 257 ms | 3.15 ms | 4.96 ms |

Native cancellation returned the Run button in a median of 265 ms across five samples, with a range of 257–295 ms. These measurements support retaining current event delivery. A future performance change should measure the effect of reusing Gantt rows while checking equivalent visible snapshots.

For T22, seven batches of 60 iterations measured flat graph reconstruction at 8.16, 117.24 and 244.62 µs for 1, 16 and 32 component instances. The matching full plan compilations took 330.85, 5265.18 and 10855.24 µs. Reconstruction accounted for roughly 2.2–2.5% of compilation in these cases. The engine retains the existing graph handoff and reusable execution plans.
