---
name: "smartflow-sandbox-review-change"
description: "Review a SmartFlow Sandbox diff or branch read-only for behavior regressions, compatibility, data integrity and verification gaps."
---

# Review a SmartFlow Sandbox change

1. Use a separate [read-only assignment](../../../docs/agents/workflow.md#read-only-assignments) as `change-reviewer`. If you contributed to the change, including tests, request a different reviewer. Read [AGENTS.md](../../../AGENTS.md), confirm the intended base and acceptance criteria, and inspect the diff plus relevant untracked files.
2. Trace the changed behavior through callers and affected boundaries. Check the [project review criteria](../../../docs/agents/project.md#change-reviewer), including compatibility, recovery, cancellation and data integrity where relevant. Look for agreed behavior that is missing or different, tests that would still pass if the behavior were wrong, and changes outside the request.
3. For each feature and bug fix, check the [TDD evidence](../smartflow-sandbox-tdd/SKILL.md) against the original behavior and final diff. Inspect changed assertions, tester findings and retests against the current candidate. Ask the primary agent for missing evidence or checks requiring writes. Do not create artifacts, change files or the Git index, install dependencies, delegate or request more permissions.
4. Lead with reproducible findings in severity order, giving file/line, trigger and user impact. If no actionable findings remain, say so and list material verification gaps. Distinguish observed platform behavior from inference.
