---
name: "smartflow-sandbox-review-change"
description: "Review a SmartFlow Sandbox diff or branch read-only for native workspace widget regressions, graph compatibility, SDK boundaries and verification gaps."
---

# Review a SmartFlow Sandbox change

1. Review in a separate agent or session. If you contributed to the change, including tests, request a different reviewer. Read [AGENTS.md](../../../AGENTS.md), confirm the intended base and acceptance criteria, and inspect the diff plus relevant untracked files. Use the [shared workflow](../../../docs/agents/workflow.md) to identify the affected entry point.
2. Trace the changed behavior through native widgets, retained documents, runner or Python/SDK boundaries as appropriate. Check graph/workspace compatibility, undo/redo, atomic recovery, UI thread ownership, cancellation, cache identity and worker transport where affected.
3. For each feature and bug fix, check the [TDD evidence](../smartflow-sandbox-tdd/SKILL.md) against the original behavior and final diff. Inspect changed assertions, tester findings and retests against the current candidate. Run only checks that preserve source files and the Git index. Generated build/test artifacts may go in ignored directories. Do not edit, stage, commit, install dependencies, push or merge during review.
4. Lead with reproducible findings in severity order, giving file/line, trigger and user impact. If no actionable findings remain, say so and list material verification gaps. Do not substitute browser results for native desktop evidence.
