---
name: "smartflow-sandbox-test"
description: "Explore uncertain SmartFlow Sandbox behavior, reproduce failures and assess evidence independently."
---

<!-- managed-workflow -->
# Investigate behavior

Name the unresolved behavior, expected result and trial limit. Use a passing control and change one condition at a time. Choose [UI](../../../docs/agents/ui.md), [data](../../../docs/agents/data.md) or both. Follow the [trial guide](../../../docs/agents/testing.md) and [project guidance](../../../docs/agents/project.md#tester).

An independent tester uses a [read-only session](../../../docs/agents/workflow.md#read-only-assignments). Decline if you contributed. Give the primary agent precise steps for builds, writes or UI actions, each with its passing result. The primary agent runs authorized trials in isolation and returns unclear observations for assessment. For a read-only request, return proposed trials and gaps.

Separate direct observations from supplied results. Give the smallest reproduction, expected and actual outcomes, platform, impact, frequency, seed if relevant and gaps. After a fix, repeat the original trial on the corrected candidate. The primary agent routes confirmed defects through [implementation](../smartflow-sandbox-implement/SKILL.md).
