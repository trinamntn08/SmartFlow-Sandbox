---
name: "smartflow-sandbox-orchestrate"
description: "Coordinate dependent or parallel SmartFlow Sandbox work and resume handoffs."
---

<!-- managed-workflow -->
# Coordinate work

The primary agent owns integration. Follow [delegation rules](../../../AGENTS.md). Keep planning and reviews read-only. For dependent work or a handoff, keep one [task record](../../../docs/agents/handoff_template.md) per task in ignored scratch space. Give it to each helper as the brief. On resume compare the recorded revision, edits and evidence with the current tree.

Agree on contracts, shared fixtures and dependencies before splitting work. The primary agent [assigns worktrees](../../../docs/agents/workflow.md#task-worktrees) and task branches. Give each `developer` a bounded outcome, checkout path, branch, baseline, exclusive files, relevant constraints and checks. Use one writer per checkout and at most three concurrent workers. Divide CPU and memory between builds. Serialize checks sharing ports, fixtures or output directories. Wait for writers and builds to stop before handoff or reuse. Share paths and essential evidence instead of full transcripts.

Use [implementation](../smartflow-sandbox-implement/SKILL.md) for changes. For separate test authorship, confirm the expected failure before starting dependent work. Integrate and rerun the same assertions. Reassess risk and unresolved behavior separately. Use a read-only `tester` for [trials](../smartflow-sandbox-test/SKILL.md) and a separate read-only `reviewer` for [review](../smartflow-sandbox-review/SKILL.md) when triggered. Record remaining gaps and follow [Git rules](../../../AGENTS.md#git-and-scope).
