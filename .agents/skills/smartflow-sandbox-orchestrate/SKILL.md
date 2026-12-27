---
name: "smartflow-sandbox-orchestrate"
description: "Coordinate dependent SmartFlow Sandbox changes, independent graph and workspace testing, or a resumed handoff."
---

# Coordinate SmartFlow Sandbox work

Act as the primary agent. Follow [AGENTS.md](../../../AGENTS.md) and the [shared workflow](../../../docs/agents/workflow.md). For a single focused fix use [delivery](../smartflow-sandbox-deliver-feature/SKILL.md) with one builder and a separate reviewer.

For planning, review or testing alone, stay read-only and return the requested plan, findings or evidence. Skip implementation and publication. For an implementation request, follow these steps.

1. **Define the outcome.** Check the branch, starting commit and existing edits. Identify the entry point, a passing control, the requested behavior, a failure case and applicable checks. For dependent edits or a handoff, maintain one task record under the [project instructions](../../../docs/agents/project.md) with the [handoff details](../../../docs/agents/handoff_template.md). Reconcile it with the current tree on resume.
2. **Assign ownership.** Settle shared contracts, workflow formats, fixtures and dependencies first. Give `domain-builder` domain and integration work and `ui-builder` the interface work. Assign each file to one writer. Specify prerequisites, acceptance cases and evidence. Run independent assignments in parallel within session limits. Serialize work that shares output paths, sessions or ports.
3. **Establish the failure.** Follow [TDD](../smartflow-sandbox-tdd/SKILL.md). Builders own focused tests. For shared cases, assign `tdd-engineer` the relevant test files and confirm the intended failure before releasing dependent implementation work. Revisit affected cases if a contract changes.
4. **Integrate and challenge.** Use [read-only assignments](../../../docs/agents/workflow.md#read-only-assignments) for testers and reviewers. Give `graph-tester` and `workspace-tester` the [relevant journeys](../../../docs/agents/workflow.md#exploratory-testing) on one stable candidate. Run their trials and return the evidence. Route confirmed failures through a regression test and correction. Repeat each affected trial for the original tester to reassess.
5. **Close.** Give a separate `change-reviewer` the final diff, authors and evidence for [independent review](../smartflow-sandbox-review-change/SKILL.md). Resolve findings and recheck corrections. Report the candidate, observed results, skipped checks and open risks. Follow the [Git rules](../../../AGENTS.md#git-and-scope) for completed changes.
