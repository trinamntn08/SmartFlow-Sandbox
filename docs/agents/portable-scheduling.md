# Portable scheduling for external hosts

Branch `feat/portable-scheduling` started clean at `612243f`. Preserve the Qt SDK, graph schema 2,
existing thread and resource policies, and the difference between previews and final results.
The companion [SmartSmash integration](https://github.com/trinamntn08/SmartSmash/blob/feat/sandbox-engine/docs/plans/sandbox-engine.md) pins a tested revision after this lands.

The domain builder owns RunScheduler, PortableRun and its C++ tests. The primary owns CMake,
the WebAssembly build and proof, documentation, installation and integration checks.
The native Count → Double test first failed on the missing SDK API. A regression with one
producer on both a streaming and a regular port then exposed early dispatch. The corrected
MinGW test passed including this case, partial-chain retraction, typed port rejection, cancellation,
independent branches and optional inputs. The WebAssembly proof first had no module to load.

Windows baseline CTest passed all nine suites. The candidate builds the same portableRun.cpp
for the Windows SDK and freestanding WebAssembly. Chrome, Node and the offline Android 35
WebView returned [[2,4,6],[2],[2,4,6]] and [3,2,5,2] for the failure branches. The Android emulator
showed a system UI timeout during startup. The local WebView result was read directly over ADB.
The independent domain tester inspected the diff against 612243f and proposed competing producers
and cancellation after settlement. No defect was reported. Final verification and review follow.

The first MSVC link overlapped a change to the typed port interface. A cleanly sequenced
Release rebuild and all ten CTest suites passed. The installed external Qt host passed
`--verify`. The two additional trials each ran once in Node. Competing producers retained
the original wire, giving [3,2,5]. Cancellation after settlement gave [2,6,6] and a fresh run
gave [2,2,2]. All 42 PDF pages rendered, with the original 41 pixel-identical.
The integrated review covers the staged changes against 612243f. See the accompanying
integration checklist for the final commit pair, installed checks and review outcome.
