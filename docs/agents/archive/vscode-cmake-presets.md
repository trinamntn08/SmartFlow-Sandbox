# Task: Configure VS Code CMake Tools

## Baseline and acceptance

- Baseline: `main` at `c8205c8`, clean working tree.
- Provide Release, RelWithDebInfo, and Debug configurations for the Windows x64 MSVC/Qt kit in VS Code CMake Tools.
- Keep machine-specific paths in ignored local configuration. Preserve existing build and installation behavior.

## Implementation and verification

- Added shared configure, build and test presets, VS Code debugger settings, and an example ignored local Qt preset.
- Fixed a dangling JSON reference in the runner and a similar test helper; both surfaced during Debug testing.
- Configured with the local Qt 6.11.1 MSVC x64 kit and built all three configurations. Each corresponding CTest preset passed all four tests.
- In VS Code, selected the local configure preset and confirmed the Release, RelWithDebInfo, and Debug build choices. Selected Debug and the `smartflow-sandbox` launch target; F5 opened the native workspace widget under the configured debugger.
- `python tools/check_agents.py` passed. The local user preset and build tree remain ignored.
