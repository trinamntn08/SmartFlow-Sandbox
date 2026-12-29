# Shared workflow SDK

Started with clean Windows checkouts on feat/shared-smartflow-sdk at dcf1b2f and refactor/consume-smartflow-sdk at SmartSmash 0c06461. Keep schema 2 documents, existing ABI 1 callers, legacy browser drafts and on-device replay working.

| Step | Owner | Acceptance |
| --- | --- | --- |
| Native numeric rules | Native and interface builders | Accept whole numbers, reject fractions in the inspector and execution, preserve existing decimals |
| Portable checks | Portable builder | Reject incompatible and cyclic proposals, expose missing ports and limits, retain scheduling |
| Workspace | Interface builder and primary | Both hosts read the same layout fixture, preserve local extensions and drafts |
| TypeScript SDK | Portable builder and primary | Prepare and run independently, preserve cancellation and previews |
| Process helper | Native builder | Keep Python errors, Node events and Windows cancellation |
| Integration | Primary | Release, installed host, WASM and browser checks, separate read-only review |

The two editors use different toolkits. Share document and validation rules now. Reassess React components when another browser host needs them.

## Regression evidence

- The native builder reproduced the accepted fraction in core and a cancelled worker that tried to start. Both checks passed after the SDK changes. The interface builder reproduced a committed 3.5 in the inspector and 166667.5 in the downstream Windows host without its previous workaround. Native Qt tests now restore the previous integer with feedback and accept the next valid edit.
- The portable builder reproduced missing validation exports with the old module and missing limits with the old bridge. The shared workspace test failed with the earlier host implementation. The new WASM proof, standalone TypeScript runner (21 to 42) and shared layout tests passed. The same fixture now runs under Qt. Isolating duplicate panels confirmed fallback, input immutability and idempotence.
- The primary verified the Windows Release build and all 10 CTest suites, installed Python tests (29 each with system and bundled Python), Python example, external Qt host and installed desktop result 21. Both downstream host tests passed. The production replay and all 12 full preset artifacts matched the prior baseline. All four saved presets survived Chrome exchange unchanged.
- Zig 0.14.1 produced SHA-256 `5c96be82992ece5a6cf09c07f801a797dc408376304cd5f3843dd5e9deb2a1d4`. Clang-format 16.0.5 passed changed lines, as did whitespace, public headers and 100 tool tests. All 43 architecture PDF pages were rendered. The original 42 pages retained identical rendering.
- The primary owns build scripts, packaging, defaults, fixture integration, documentation and validation. Review the staged diff against dcf1b2f in a separate read-only session. Windows is the verified platform. Linux remains a CI check.

The independent reviewer found a lost workspace extension and a stale preview hiding published data. The interface and portable builders added reproductions and fixed both. The rebuilt package passed both standalone suites including cancellation, replacement, retraction, cache reuse, extension preservation and duplicate panels. The downstream desktop-host test also verified the decoder PID was gone after cancellation. A separate Qt host changed 21 to 24.5 with a decimal factor, undid and redid the edit and reopened the saved workspace at 24.5.
