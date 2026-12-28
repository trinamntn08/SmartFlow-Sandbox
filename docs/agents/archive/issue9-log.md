# Issue 9 log module

## Baseline and acceptance

Windows main at 4f7095d matched origin with no existing edits. Port the logging changes from [issue 9](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/9) without importing 57 unpublished commits. Use existing selection, layout and Viewer APIs. Keep graph and SDK formats unchanged. Default desktop sessions write local JSON Lines files and keep a tail after abnormal exit. Enable local crash dumps only with SMARTFLOW_CRASH_REPORTS=ON. Embedded hosts retain their message handler.

## Ownership and test evidence

| Owner | Case and observed failure | Result |
| --- | --- | --- |
| Domain builder | AppLog core, crash capture and Python bridge. PythonHostTests.test_long_failure_starts_with_a_complete_line exposed an unlabeled password suffix and partial lines in six cases on the baseline. | Same test passed. The runner omits a partial line when no complete line fits. |
| UI builder | Desktop, workspace and panel. workspace-state-test reported zero messages in four new tests. The logTracksRunsAndScopedSteps control passed. chosenRunLeavesTheHistory jumped from row 20 to 121 with a hidden update. | Focused state and Log checks passed, including embedded handler ownership. |
| UI builder | On the port, endOfTheRunComesBeforeTheNextDocumentsMessages passed with the same ID but labeled the host warning with start instead of other after a graph change. | Both cases passed after updating the ID before host callbacks. |
| Primary | Build, packaging, boundaries, docs and native trials. A baseline launch in an isolated profile had no session JSONL. CMake 3.23 omitted generated Qt objects when archiving the widget. | Desktop logs observed. Including generated panel code in the respective translation units fixed both builds. |

## Windows verification

- Visual Studio 2022, Qt 6.11.1, CMake 3.23, Release. Full CTest passed 8/8 by default and 9/9 with crash reports. Coverage includes filtering, selection, scrolling, copying and export, rotation, concurrent writers, cleanup, redaction and local crash capture.
- Clean installs included the handler and licenses only with crash reports enabled. The installed default SDK passed 23 Python tests with each interpreter. The Python example produced 7 and 12. The external Qt host passed --verify.
- Rendered all 36 architecture PDF pages and checked link destinations. Changed lines passed clang-format 20.1.8. The agent checks included 98 unit tests.
- No Linux build or genuine disk exhaustion trial. Text masking depends on recognized formats. Memory dumps may contain private data. See the [module limits](../../../src/applog/README.md#limits).

## Exploration and review

The read-only domain and UI testers proposed two-instance, retry, panel and host trials. Two installed processes sharing an isolated profile produced 21 and distinct logs. The killed process left a tail and no end marker. The other closed normally and removed its tail. A restart preserved the earlier tail and ran successfully. The native Log showed six events. The embedded host test kept the original handler, received each marker once and created no files.

With a file blocking the log directory, the app left the file intact and returned 21. After the directory became available, the one-minute retry wrote seven queued records. Another run wrote new records and updated the tail. Closing removed the tail.

Search received focus in the native Log. With six entries paused and the panel closed, editing Factor to 5 and running produced 35. Reopening showed six of eleven entries. Resume showed all eleven. Clear left 35 intact and restart restored the edit. The read-only testers found no defect in the supplied results. Cycle rejection, undo and redo, clipboard and export were covered by automated tests only.

The final installed desktop ran two workspaces concurrently with factors 3 and 5, yielding 21 and 35. The run IDs in each JSONL file matched its own tail and never crossed sessions. The abnormal exit and restart checks passed again. In a separate disposable install a Python failure containing a synthetic token after a mixed-space Bearer option produced masked text in both files.

## Independent review

The read-only change reviewer examined the staged implementation and tests against 4f7095d. The initial review found leaks with repeated whitespace after Bearer and with an at sign in URL queries. Follow-up reviews found related failures in assignments and command options. The domain builder reproduced each before correcting it. The focused `redactsText` and `sessionHidesSecretsEverywhere` checks went from four, six and four failures respectively to 114, 120 and 125 passing checks.

The final read-only review of redaction blob `6409920` and test blob `4c81afc` cleared the corrections subject to both full suites passing. The primary rebuilt, installed and ran `ctest -C Release --output-on-failure` in both build trees. All eight default and nine opt-in tests passed on the reviewed code.
