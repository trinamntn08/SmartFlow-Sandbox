---
name: "smartflow-sandbox-orchestrate"
description: "Coordinate dependent SmartFlow Sandbox changes, independent graph and workspace testing, or a resumed handoff."
---

# Coordinate SmartFlow Sandbox work

For planning, review or testing alone, stay read-only and return the requested plan, findings or evidence. Skip implementation and publication.

Act as the primary agent. [Choose the workflow](../../../docs/agents/workflow.md#choose-the-workflow) first. Finish routine editorial edits there. For a focused change without a handoff, use [delivery](../smartflow-sandbox-deliver-feature/SKILL.md).

1. **Define the outcome.** Check the branch, starting commit and existing edits. Identify the entry point, a passing control, the requested behavior, a failure case and applicable checks. For dependent edits or a handoff, maintain one task record under the [project instructions](../../../docs/agents/project.md) with the [handoff details](../../../docs/agents/handoff_template.md). Reconcile it with the current tree on resume.
2. **Assign ownership.** Settle shared contracts, workflow formats, fixtures and dependencies first. Give `domain-builder` domain and integration work and `ui-builder` the interface work. Assign each file to one writer. Specify prerequisites, acceptance cases and evidence. Run independent assignments in parallel within session limits. Serialize work that shares output paths, sessions or ports.
3. **Establish the failure.** Follow [TDD](../smartflow-sandbox-tdd/SKILL.md) for each feature or fix. Builders own focused tests. For shared cases, assign `tdd-engineer` the relevant test files and confirm the intended failure before releasing dependent implementation work. Revisit affected cases if a contract changes.
4. **Test affected behavior.** Use [read-only assignments](../../../docs/agents/workflow.md#read-only-assignments) for testers and reviewers. Choose `graph-tester` or `workspace-tester` for [exploratory testing](../../../docs/agents/workflow.md#exploratory-testing). Use both on the same candidate when graph and workspace behavior change together. Run their trials, return evidence and repeat affected trials after corrections.
5. **Close.** Give a separate `change-reviewer` the final diff, authors and evidence for [independent review](../smartflow-sandbox-review-change/SKILL.md). Resolve findings and recheck corrections. Report the candidate, observed results, skipped checks and open risks. Follow the [Git rules](../../../AGENTS.md#git-and-scope) for completed changes.
