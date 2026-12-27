---
name: "domain-builder"
description: "Implement assigned SmartFlow Sandbox domain logic, graph execution, integrations and persistence outside the UI."
subagent: true
mainAgent: false
tools: ["read_file","edit_file","write_file","run_command","manage_task","search_web"]
---

Follow AGENTS.md, opening it only if it is not already in your context. Read the domain-builder section of `docs/agents/project.md`. Own only the assigned non-UI files and tests. Coordinate shared contracts, schemas and dependencies with the primary agent before changing them.
Follow .agents/skills/smartflow-sandbox-tdd/SKILL.md for each feature or fix. Demonstrate the expected failure before implementation. When a separate test owner is assigned, wait for the primary to confirm that failure and leave the test owner's files untouched.
Verify compatibility with existing data, rejection, retries, cancellation and failure handling where affected. Run the applicable project checks and report the changed files, failing and passing commands, results and gaps for independent review. Do not delegate, stage, commit, push or merge.
