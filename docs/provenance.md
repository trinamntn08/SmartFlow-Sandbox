# Source references

The behavioral reference is SmartSmash commit `6e4c32fe8407d1876c65324486746b0e28c46ddc`. UI and persistence follow `src/rd-pipeline`, and the graph model started from `src/flow`. The screenshots come from the reference UI. The two workspace fixtures preserve the reference layout and wiring, with nodes updated to `stepType` and their graph schema set to version 2. Its MIT notice is in `notices/smartsmash.txt`.

The native reference is SmartFlow commit `45dd6fdb523f199e0767ac7dbcdee88d2695b8a1`. Its QtNodes canvas depends on a separate retained project model and its scene/data extension SDK uses the copied tp_pipeline family. The reference reports an undecided project distribution license. The sandbox uses an independent implementation against Qt and the Python standard library. No native sources or vendored dependencies from that checkout are included.

Windows builds with crash reports contain code from [sentry-native](https://github.com/getsentry/sentry-native) 0.17.8 (MIT) and its copy of Crashpad (Apache 2.0). The build downloads the release archive and installs the license texts as `docs/notices/crash-handler-licenses.txt`. The rest of `src/applog` is this repository's own work.

## Coding-agent setup

The coding-agent setup is adapted from SmartSmash at the same `6e4c32fe8407d1876c65324486746b0e28c46ddc` revision: root instructions, `ui-builder`, `domain-builder`, `change-reviewer`, shared delivery/review skills, Claude wrappers, and client setup conventions. The adapted files use this repository's native Qt/C++ and Python paths and checks. Antigravity definitions and a setup consistency checker are included here. SmartSmash's MIT notice also covers this adapted material; its repository-specific push/merge authorization is not carried over.

SmartScene at `92ec3429db71074dcb8fb47ed17a8ea62acfa4af` informed the [coordination workflow](agents/workflow.md), shared test ownership, exploratory testing and regression tests for the agent checker. SmartFlow retains its own graph and native workspace responsibilities, independent review requirement and session model inheritance. See the [integration record](agents/archive/agent-setup.md).

## Checkpoints

1. `437bb26` — Portable version-1 document reader, registry, typed validation, single-worker executor with timing, cache and transient preview events, and isolated Python operation bridge. Release build and core CTest passed on Windows with Qt 6.11.1.

2. `5f0a87f` — Embeddable Qt workspace widget, reference fixtures, sandbox and installed integration examples. Core and Qt CTest passed, the reference browser re-read the edited native export, and the installed desktop ran the mixed graph, restored its edited arrangement and ran again. The external Qt host returned its greeting and all three installed Python checks passed.

3. Added downstream inspection previews, Python generator output, UTF-8 transport, build-tree runtime staging, file-menu and wire-rendering regression tests, public integration instructions and the comparison report. Built and verified the independent source copy and the installed SDK.

4. Added the version-1 project file around the version-1 graphs: headless project functions, workspace widget graph selector with per-graph undo, project recovery with migration of version-1 recovery files, and project input for `smartflow-run` and the Python registry. The format is this repository's own; no SmartFlow project code or files are included.

5. Added the execution engine: several outputs per step, Sequential and Parallel scheduling with a thread budget and per-algorithm policy, failure isolation, progress reporting from C++ and Python, and live updates in the workspace widget. It is written against Qt and the standard library from the behavior described in the review; no SmartFlow scheduler code is included.

6. Added components and Use mode: a component definition format of this repository's own, instances that embed their definition, creation from chosen steps, expansion, execution as the instance's steps with per-step caching and reports, a per-project library, graph add and remove, and a Use mode that presents one instance as a tool. Written from the behavior described in the review; no SmartFlow component code or file format is included, and the Sandbox does not read SmartFlow component files.

Checkpoints 4–6 were recovered from the full diffs attached to [GitHub issue 1](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/1), recorded there as `3ad34a7` and `9361e2f` against baseline `0793222`. The [integration record](agents/archive/issue-1-integration.md) identifies all three downloaded attachments, review corrections and verification performed in this checkout.

7. The refactor review follow-ups landed at `0851bf6`. The schema 2 port of the later Flow and workspace refactor landed at `047d43a`, and its architecture attachment was incorporated at `25a7ca2`. [GitHub issue #2](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/2) · [GitHub issue #3](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/3)

8. Single-definition projects and portable graph exports, the related workspace behavior, and the agent setup checks were implemented from the December 25 change record against `25a7ca2`. The commits cited by the attachment were unavailable from the published repository. [GitHub issue #4](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/4) · [Verification](verification.md#single-component-definitions)
