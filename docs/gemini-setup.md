# Gemini and Antigravity setup

Open the repository root and start a fresh session. [AGENTS.md](../AGENTS.md) is the shared source of project rules. [GEMINI.md](../GEMINI.md) imports it for Gemini CLI using `@./AGENTS.md`. See [Gemini context imports](https://geminicli.com/docs/cli/gemini-md/).

For each new feature or bug fix, assign a builder and a different read-only reviewer. Use separate subagents or separate agent sessions. The delivery and review workflows both use [smartflow-sandbox-tdd](../.agents/skills/smartflow-sandbox-tdd/SKILL.md) for test-first development and independent review.

## Gemini CLI

The [six project roles](../AGENTS.md#project-roles-and-skills) live in [.gemini/agents/](../.gemini/agents/). They share names, descriptions and instructions with the other clients, with Gemini-specific tool names. Models inherit the main session. Use `/agents` to inspect available roles and `/memory show` to inspect loaded guidance. See [Gemini CLI subagents](https://geminicli.com/docs/core/subagents/).

The four workflows live in [.agents/skills/](../.agents/skills/). Use [smartflow-sandbox-orchestrate](../.agents/skills/smartflow-sandbox-orchestrate/SKILL.md) to coordinate shared tests and separate graph and workspace checks. Use your client's skill discovery or open the requested skill file directly. See [Gemini skills](https://geminicli.com/docs/cli/skills/).

## Antigravity

The workspace plugin [.agents/plugins/smartflow-sandbox/](../.agents/plugins/smartflow-sandbox/plugin.json) contains the same six roles. Shared skills remain in `.agents/skills/`. Antigravity also reads root workspace guidance. See [customization discovery](https://antigravity.google/docs/customization-discovery/).

Inspect discovered customizations in a fresh session. Where the CLI is installed, validate the plugin with `agy plugin validate .agents/plugins/smartflow-sandbox` and inspect agents with `agy agents`. These are workspace roles intended for use in this checkout. See [plugin authoring and validation](https://antigravity.google/docs/build-plugins).

## Verify the setup

Run the [setup checks](agents/workflow.md#maintain-this-setup). For the two testers and reviewer, [Gemini CLI](https://geminicli.com/docs/core/subagents/) limits tools to `read_file`, `list_directory`, `glob` and `grep_search`. [Antigravity](https://antigravity.google/docs/subagents/) excludes default components and permits `read_file` and `send_message` so findings can reach the parent. Neither tool list contains a shell or editor. Follow the [read-only assignment procedure](agents/workflow.md#read-only-assignments) to supply diffs, paths and trial results.

[Adaptation source](provenance.md)
