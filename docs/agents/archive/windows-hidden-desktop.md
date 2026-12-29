# Hidden Windows desktops for automated tests

## Baseline and acceptance

- Branch `codex/windows-hidden-test-desktop`, starting at `7463a7a` on `main`. Work uses a linked checkout to preserve the ongoing issue 12 edits.
- Normal Windows CTest commands and installed CI verification use separate Win32 desktops. Tests can create native windows without switching the active desktop. Linux keeps its CTest commands.
- The Windows launcher must preserve command arguments, output, exit status, environment and current directory. Descendants must stay on the test desktop and be cleaned up on completion or cancellation. Desktop creation or process launch failures must fail the test.
- The installed native smoke test must find the app, invoke Number scale, observe 21, and close cleanly. The interactive layout and screenshot check continues to use the active desktop for keyboard and mouse input.

## Ownership and steps

| Step | Owner | Files |
| --- | --- | --- |
| Win32 launcher and regression | `desktop_launcher` domain builder | `tests/windowsHiddenDesktop.cpp`, `tests/test_hidden_desktop.py` |
| CTest, CI, smoke integration and documentation | Primary | `tests/CMakeLists.txt`, `tests/desktop.py`, `.github/workflows/native-build.yml`, `README.md`, `docs/verification.md` |
| Independent verification and final review | Read-only sessions | Stable integrated diff and evidence |

## Test evidence

`python -B tests/test_hidden_desktop.py --direct HiddenDesktopTests.test_isolation_and_command_contract` failed on the baseline because the probe and caller were both on `Default`. The previous CTest registration also showed `workspace-test.exe` invoked directly by `ctest -N -V -R '^workspace$'`.

On Windows x64 with MSVC 19.37, Qt 6.11.1 and CMake 3.23, the Release build and all nine CTest suites passed in 94.22 seconds. The native window probe found its window only on the private desktop. The probe child inherited that desktop. The launcher preserved arguments, working directory, environment, stdout, stderr and exit code 23. Launching a missing executable failed with a diagnostic. Ending the launcher cleaned up its descendants.

Separate probes checked 262,145 bytes on each of stdin, stdout and stderr, cleanup after normal exit, and distinct desktops for two concurrent launches. The generated CTest registration showed all eight existing Windows tests using the launcher. The optional `applog-crash` test also passed with crash reporting enabled.

A fresh Release install passed the Windows desktop smoke test. An independent Win32 window query observed the application and its automation process on the same hidden desktop and confirmed the application window was absent from `Default`. Number scale returned 21 and the process exited cleanly. The installed Python suite passed 26 tests each under system Python 3.13 and bundled Python 3.10. The Python example returned `{"offset": 12, "source": 7}`, and the installed external Qt host passed `--verify`.

Clang-format 16.0.5 passed on the launcher. The source checks, including all 98 tools tests, passed. Linux registration was inspected locally. The native workflow includes a Linux build and CTest run.

## Independent review

The separate read-only `change-reviewer` session inspected the integrated code and the generated CMake 3.23 test registrations against `7463a7a` and reported no actionable defects. The separate probes above cover input propagation and normal-exit cleanup raised in review.
