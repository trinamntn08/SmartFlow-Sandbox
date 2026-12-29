# Integrate the review fixes from issue #12

## Baseline and acceptance

- Branch `codex/issue-12-review-fixes` from `7463a7a` on `origin/main`. The checkout was clean before fast-forwarding. PR #8 is separate.
- The [issue attachment](https://github.com/user-attachments/files/36963115/13-review-fixes-after-merge.md) applies against that base. Attachment SHA-256 is `c0fd698b325137485570f3751e0eeeb475612f9baf822b25ce8703f4fe0620df`.
- Mask the URL credentials and labelled secrets in the attachment and correct its two new redaction regressions. Preserve ordinary URLs and non-secret query fields. Report the type, file and line for oversized Python exceptions. Activate Log rows safely with Enter and double-click, including when a host closes the widget.
- Preserve graph schema 2, saved files, existing public headers and object names, and the toolbar and Gantt behavior.

## Ownership and regression evidence

- The redaction builder owns `src/applog/redaction.cpp` and `tests/applog.cpp`. The Python builder owns the worker, Python README and host tests. The UI builder owns the workspace and toolbar code and Log tests. The primary owns the guides, integration checks and Git writes. Read-only domain and UI testers designed bounded trials.
- The attachment's eight redaction rows failed against the base with tests only. Five additional comparison rows failed against the attachment before correction. Additional tests reproduced the issues found in review with preceding query flags, dotted names and other secret-name forms.
- With tests only, six oversized Python cases had no origin summary. The regular traceback control passed. An isolated runner also reported the generic 4096-byte omission before the worker fix. After the worker fix and the review regression test for a stateful exception, all 29 cases passed with the installed runner under both system CPython 3.13 and bundled CPython 3.10.
- The tests-only workspace build failed all five targeted cases for stale activation, pending close or synchronous host deletion. The fixes passed all six cases on Windows with both the offscreen and native Qt platforms, including host deletion on double-click.

## Verification

- All 41 architecture PDF pages rendered with Poppler and were inspected. The final provenance correction changed page 1. Pages 2 through 41 match the supplied PDF pixel for pixel. The 35 repository link destinations were checked against the candidate tree.
- Windows x64 with MSVC 19.37 and Qt 6.11.1. The installed external Qt host passed --verify. The native app produced 21 in Number scale. A single Log click preserved the selection and a double-click selected the source node in both palettes. Idle and running toolbar screenshots matched the baseline. Changed C++ lines matched clang-format 16.0.5. The agent checker and 98 tooling tests passed.
- The final redaction suite passed 177 focused cases. An independent comparison of 242,967 deterministic URI query, fragment and JDBC inputs found that the candidate masked both test values in all 214,407 inputs fully masked by the baseline. The Windows crash-capture suite passed with `SMARTFLOW_CRASH_REPORTS=ON`.

## Independent review

The first read-only review found empty-port queries with preceding flags, repeated exception formatting and unclear guide provenance. A read-only follow-up confirmed those fixes and found the remaining dotted-name case. The redaction follow-ups cover dotted keys, bare flags containing @, padded ports, JDBC userinfo and SQL Server field boundaries. New tests reproduced visible credentials or changed valid output before each correction. For ambiguous SQL Server strings, the Log masks overlapping possible credentials together. The original ambiguity cases and oversized sys.exit() output are documented in the issue attachment.

The final read-only follow-up on the SQL Server field boundaries found no actionable issues. Review session: 01a2c1a1-e9ac-7980-8a91-21cbc56e199e. The primary confirmed the reviewed blobs against the staged files, including the 177-case passing rerun.

The integration branch was rebased onto 72d0917 before publication. That commit adds a hidden-desktop Windows test harness and does not overlap the reviewed files.
