# Task: Configure and apply clang-format

## Baseline and acceptance

- Baseline: `main` at `7662d0c`; `src/app/desktop/main.cpp` contains a pre-existing user edit.
- Provide a shared clang-format configuration, format the tracked C++ source and headers, and document how to check formatting.
- Preserve the pre-existing edit, public interfaces, and runtime behavior.

## Ownership and steps

| Step | Owner | Paths | State |
| --- | --- | --- | --- |
| Configure and apply C++ formatting | Primary | `.clang-format`, tracked C++ files | Complete |
| Verify formatting, build, tests and native application | Primary | Build and isolated profile | Complete |

## Verification

- Visual Studio's clang-format 16.0.5 was already installed; all 53 tracked C++ files passed `--dry-run --Werror`.
- Release build, all four CTest suites, installation, nine installed Python host tests, and external Qt host verification passed.
- Installed desktop automation passed run, edit, close, reopen and rerun with an isolated profile.
- The pre-existing desktop `main.cpp` edit is preserved separately from the formatted baseline.
