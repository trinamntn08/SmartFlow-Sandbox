# Shared workflow editing and operations

Start from 9efb7b4 on feat/workflow-editing-sdk and SmartSmash db58d8a on refactor/shared-workflow-editing. Both checkouts were clean. Keep existing APIs and document formats. Target Windows Release, browser and offline consumers.

The portable builder owns graph mutations, compiler lookup and single-operation execution. The native builder owns draft validation and child responses. The interface builder owns Qt constants and the two downstream editors. The primary owns shared workspace contracts, defaults, packaging, architecture and validation.

Acceptance covers rewiring and deletion in drafts, tall cards, anchored zoom, bounded undo, unavailable methods, bad integer settings, operation versions, progress, final results and cancellation. Verify with standalone SDK tests, full CTest, installed Python and Qt, downstream desktop, browser, offline trials and independent review.

## Evidence from the implementation

- The portable builder reproduced missing graph edits and single-step dispatch against 9efb7b4. The inherited input test previously accepted an absent value. Rewiring also reproduced stale endpoint data. The standalone TypeScript suite and downstream adapter tests now pass.
- The primary verified the old module lacked card placement, then passed the workspace suite for tall and neighboring cards, zoom limits, fit and 100 history entries. The interface builder reproduced overlapping cards and a 257th edge in Chrome. Both cases passed after integration.
- The native builder reproduced a missing registry API and a second accepted terminal message. Release core, Python host and public header tests passed after implementation.
- Independent trial inputs covered duplicate-ID removal, a missing input, reconnection and inherited input rejection. Both runs retained the original wire, restored 14 after reconnection and rejected the inherited input. The architecture PDF was rendered on all 43 pages. The first 42 pages retained identical rendering.
- A separate read-only reviewer reproduced an async host check that failed after dispatch and a cancelled operation reporting progress and success. The portable builder reproduced both missing rejections and fixed them. The updated standalone tests verify cancellation during validation and execution, asynchronous rejection, and ignored late progress. Two Chrome trials confirmed a clear 312-unit offset, centered fit and identical exported positions and viewport through undo and redo.
- A follow-up review identified lost prototype methods in class-based hosts. The builder reproduced the missing method and missing enumerable fields. Tests now exercise a frozen instance, private fields, getters, concurrent calls, copied context and late progress. In two installed Qt trials the ten-input example retained a 312-unit gap between card origins through pan, fit, undo and redo. Ten thousand generated layouts matched the native collision rule using seed 710.
- A second follow-up reproduced a listener that remained registered after removal. Per-host bindings now preserve method identity across calls. EventTarget registration and removal passed along with the class receiver and cancellation controls. All ten Windows Release CTest suites passed.
