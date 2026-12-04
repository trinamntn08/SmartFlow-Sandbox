# Source references

The behavioral reference is SmartSmash commit `6e4c32fe8407d1876c65324486746b0e28c46ddc`. UI and persistence follow `src/rd-pipeline`, graph contracts follow `src/flow`. The two reference workspace fixtures and screenshots were generated through the reference UI. Its MIT notice is in `notices/SmartSmash.txt`.

The native reference is SmartFlow commit `45dd6fdb523f199e0767ac7dbcdee88d2695b8a1`. Its QtNodes canvas depends on a separate retained project model and its scene/data extension SDK uses the copied tp_pipeline family. The reference reports an undecided project distribution license. The sandbox uses an independent implementation against Qt and the Python standard library. No native sources or vendored dependencies from that checkout are included.

## Coding-agent setup

The coding-agent setup is adapted from SmartSmash at the same `6e4c32fe8407d1876c65324486746b0e28c46ddc` revision: root instructions, `ui-builder`, `domain-builder`, `change-reviewer`, shared delivery/review skills, Claude wrappers, and client setup conventions. The adapted files use this repository's native Qt/C++ and Python paths and checks. Gemini CLI definitions and a setup consistency checker are included here. SmartSmash's MIT notice also covers this adapted material; its repository-specific push/merge authorization is not carried over.

## Checkpoints

1. `437bb26` — Portable version-1 document reader, registry, typed validation, single-worker executor with timing, cache and transient preview events, and isolated Python operation bridge. Release build and core CTest passed on Windows with Qt 6.11.1.

2. `5f0a87f` — Embeddable Qt editor, reference fixtures, sandbox and installed integration examples. Core and Qt CTest passed, the reference browser re-read the edited native export, and the installed desktop ran the mixed graph, restored its edited arrangement and ran again. The external Qt host returned its greeting and all three installed Python checks passed.

3. Added downstream inspection previews, Python generator output, UTF-8 transport, build-tree runtime staging, file-menu and wire-rendering regression tests, public integration instructions and the comparison report. Built and verified the independent source copy and the installed SDK.
