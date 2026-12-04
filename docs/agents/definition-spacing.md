# Task: Separate C++ definitions consistently

## Baseline and acceptance

- Baseline: `main` at `7100588`, with an existing whitespace edit in `src/app/desktop/main.cpp`.
- Preserve the existing edit and use Allman braces and blank lines around definition blocks throughout the C++ code.

## Ownership and steps

| Step | Owner | Paths | State |
| --- | --- | --- | --- |
| Update clang-format and apply it | Primary | `.clang-format`, C++ files | Complete |
| Verify formatting, tests and native app | Primary | Build and isolated profile | Complete |

## Verification

- All 53 tracked C++ files passed clang-format 16.0.5 `--dry-run --Werror`.
- Release build, all four CTest suites, installation, nine installed Python host tests, and external Qt host verification passed.
- Installed desktop automation passed run, edit, close, reopen and rerun with an isolated profile.
- The pre-existing whitespace edit remains in the working tree; its blank line after the using directive is also required by the new formatting rule.
