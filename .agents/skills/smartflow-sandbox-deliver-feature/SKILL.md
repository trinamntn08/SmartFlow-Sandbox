---
name: "smartflow-sandbox-deliver-feature"
description: "Implement a SmartFlow Sandbox feature or fix through its native Qt, C++ host or Python entry point and verify the requested behavior."
---

# Deliver a SmartFlow Sandbox change

1. Read [AGENTS.md](../../../AGENTS.md) and the [shared workflow](../../../docs/agents/WORKFLOW.md). Identify the requested outcome, affected entry point, owned files and compatible graph/SDK contracts.
2. For dependent work or a session handoff, use the [handoff template](../../../docs/agents/HANDOFF_TEMPLATE.md). Assign UI work to `ui-builder` when available. Coordinate public headers, shared editor state and build changes with the primary agent.
3. Implement and exercise the relevant native editor, C++ host or Python journey. Check rejected edits, existing workspaces, cancellation, previews and worker failures where the changed behavior makes them relevant. Use the existing reference fixtures for document compatibility.
4. Run the applicable checks from AGENTS.md. For installation/SDK changes, exercise the installed package and external host using [INTEGRATION.md](../../../docs/INTEGRATION.md). Follow [VERIFICATION.md](../../../docs/VERIFICATION.md) for native desktop evidence; record checks you could not run.
5. Update affected commands and public contracts in the documentation. Follow the repository's commit, push and merge workflow in AGENTS.md after verification. Report the result, verification and remaining limitations.
