---
name: "{{slug}}-deliver-feature"
description: "Implement a {{project}} feature or fix through its normal user journey and verify the requested behavior."
---

# Deliver a {{project}} change

[Choose the workflow](../../../docs/agents/workflow.md#choose-the-workflow) first. Finish routine editorial edits there. Use [orchestration](../{{slug}}-orchestrate/SKILL.md) for risky or dependent changes and handoffs.

1. Identify the outcome, entry point and [owner](../../../AGENTS.md#repository-map). For each feature or fix, assign one builder to implement and test it using [TDD](../{{slug}}-tdd/SKILL.md).
2. Exercise the normal user journey and relevant failure cases. Run the applicable [checks](../../../AGENTS.md#{{checks}}) and update affected documentation.
3. Finish a [very small fix](../../../docs/agents/workflow.md#choose-the-workflow) here and report that it had no separate review. Otherwise give a separate `change-reviewer` the integrated diff and evidence for [independent review](../{{slug}}-review-change/SKILL.md). Resolve findings and obtain review of the final change before publication. Report results and gaps in the response.
