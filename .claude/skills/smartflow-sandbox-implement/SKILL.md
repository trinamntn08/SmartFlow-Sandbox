---
name: "smartflow-sandbox-implement"
description: "Implement a SmartFlow Sandbox feature or fix using a failing test, a focused change and verification."
---

<!-- managed-workflow -->
# Implement a change

Identify the observable result and affected entry point. Follow [project guidance](../../../docs/agents/project.md#developer). For a [user journey](../../../docs/agents/ui.md) or [data change](../../../docs/agents/data.md), read the relevant guide. Apply the delegation and review rules in [AGENTS.md](../../../AGENTS.md). A small isolated fix stays with the primary agent.

## Red

Write a focused test through the closest public interface. Run it against unchanged production code. Confirm the test fails for the expected reason **before changing production code**. Record the command and observed failure. A setup error does not count. If it passes, investigate the case. Use the [test guide](../../../docs/agents/testing.md) for shared fixtures or separate test authorship.

## Green

Make the smallest change that lets the same test pass. Rerun it. Never weaken the assertion to match a defect. If the requirement changes, show the corrected test failing first.

## Refactor

Simplify the code and rerun the test and affected suites. Repeat for each behavior. Check the user journey on the affected platform and any relevant failure paths. Report changed files, commands, results and gaps. The primary agent runs final [checks](../../../AGENTS.md#checks) and reassesses review triggers, including size, on the integrated diff. Without independent review, reread that diff against the acceptance criteria and say so in the report.
