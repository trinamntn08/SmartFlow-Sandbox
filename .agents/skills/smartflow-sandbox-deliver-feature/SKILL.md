---
name: "smartflow-sandbox-deliver-feature"
description: "Implement a SmartFlow Sandbox feature or fix through its native Qt, C++ host or Python entry point and verify the requested behavior."
---

# Deliver a SmartFlow Sandbox change

1. Read [AGENTS.md](../../../AGENTS.md) and the [shared workflow](../../../docs/agents/workflow.md). Identify the requested outcome, affected entry point, owned files and compatible graph and SDK interfaces.
2. Use the [shared TDD skill](../smartflow-sandbox-tdd/SKILL.md) for every new feature and bug fix. The primary agent assigns a builder and a separate reviewer for each change. Coordinate public headers, shared workspace widget state and build changes. For dependent work or a session handoff, use the [handoff template](../../../docs/agents/handoff_template.md).
3. Demonstrate the expected failure, implement the behavior, then refactor with passing tests. Exercise the relevant native workspace widget, C++ host or Python journey. Check rejected edits, existing workspaces, cancellation, previews and worker failures where relevant. Use the existing reference fixtures for document compatibility.
4. Run the applicable checks from AGENTS.md. For installation/SDK changes, exercise the installed package and external host using [integration.md](../../../docs/integration.md). Follow [verification.md](../../../docs/verification.md) for native desktop evidence; record checks you could not run.
5. Update affected commands and public interfaces in the documentation. Send the integrated diff and test evidence to a separate `change-reviewer` for [independent review](../smartflow-sandbox-review-change/SKILL.md). Resolve findings and obtain review of the final change before the primary agent follows the Git workflow in AGENTS.md. Report results and remaining limitations.
