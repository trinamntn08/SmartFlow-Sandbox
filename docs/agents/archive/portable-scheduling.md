# Portable scheduling for external hosts

Branch `feat/portable-scheduling` started clean at `612243f`. Preserve the Qt SDK, graph schema 2,
existing thread and resource policies, and the difference between previews and final results.
The companion [SmartSmash integration](https://github.com/trinamntn08/SmartSmash/blob/287edaccac61ebe6d0882ef5bf665bbb86f8fdd0/docs/plans/sandbox-engine.md) at `287edac` pins [Sandbox 0b5bd78](https://github.com/trinamntn08/SmartFlow-Sandbox/commit/0b5bd7866b9516ae1f2df082388bfe382f4e66b6).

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
and cancellation after settlement. No defect was reported. The final results are below.

The first MSVC link overlapped a change to the typed port interface. A cleanly sequenced
Release rebuild and all ten CTest suites passed. The installed external Qt host passed
`--verify`. The two additional trials each ran once in Node. Competing producers retained
the original wire, giving [3,2,5]. Cancellation after settlement gave [2,6,6] and a fresh run
gave [2,2,2]. All 42 PDF pages rendered, with the original 41 pixel-identical.
Independent review approved the changes against `612243f`. Both repositories merged the tested pair. See [portable scheduling verification](../../verification.md#portable-scheduling) for the installed checks and WebAssembly digest.
