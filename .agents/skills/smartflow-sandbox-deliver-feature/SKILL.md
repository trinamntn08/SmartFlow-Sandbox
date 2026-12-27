---
name: "smartflow-sandbox-deliver-feature"
description: "Implement a SmartFlow Sandbox feature or fix through its normal user journey and verify the requested behavior."
---

# Deliver a SmartFlow Sandbox change

1. Read [AGENTS.md](../../../AGENTS.md), [project instructions](../../../docs/agents/project.md) and the [shared workflow](../../../docs/agents/workflow.md). Identify the requested outcome, affected entry point, owned files and shared contracts.
2. Use the [shared TDD skill](../smartflow-sandbox-tdd/SKILL.md) for every new feature and bug fix. The primary agent assigns a builder and a separate reviewer for each change. Use [orchestration](../smartflow-sandbox-orchestrate/SKILL.md) for dependent assignments, shared acceptance tests or a session handoff.
3. Demonstrate the expected failure, implement the behavior, then refactor with passing tests. Exercise the changed journey through its normal entry point. Check rejected inputs, existing workspaces, cancellation, retries, previews and worker failures where relevant. Keep private data and generated test output out of Git.
4. Run the applicable [checks](../../../AGENTS.md#checks). Record actual results and any checks you could not run in the plan or handoff.
5. Update affected commands and public interfaces in the documentation. Send the integrated diff and test evidence to a separate `change-reviewer` for [independent review](../smartflow-sandbox-review-change/SKILL.md). Resolve findings and obtain review of the final change before the primary agent follows the Git workflow in AGENTS.md. Report results and remaining limitations.
