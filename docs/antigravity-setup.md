# Antigravity setup

Open the repository root and start a fresh session. Trust the workspace so Antigravity can load its agents. [AGENTS.md](../AGENTS.md) is the shared source of project rules. Antigravity reads it together with [GEMINI.md](../GEMINI.md), which holds only client-specific notes. See [customization discovery](https://antigravity.google/docs/customization-discovery/).

## Use the roles and skills

The workspace plugin [.agents/plugins/smartflow-sandbox/](../.agents/plugins/smartflow-sandbox/plugin.json) contains the [six project roles](../AGENTS.md#project-roles-and-skills). They share names, descriptions and instructions with Codex and Claude Code and inherit the session model. The four workflows live in [.agents/skills/](../.agents/skills/). Use [smartflow-sandbox-orchestrate](../.agents/skills/smartflow-sandbox-orchestrate/SKILL.md) to coordinate shared tests and separate graph and workspace checks.

For each feature or bug fix, assign a builder and a different read-only reviewer. Only a [very small fix](agents/workflow.md#choose-the-workflow) can skip the reviewer. Use separate subagents or separate agent sessions. The delivery and review workflows both use [smartflow-sandbox-tdd](../.agents/skills/smartflow-sandbox-tdd/SKILL.md).

## Read-only roles

The profiles for the two testers and the reviewer exclude the default tools. They list `read_file` for reading, `grep_search` and `find_by_name` for searches, `list_dir` for folders and `send_message` for replies. They have no shell or editor. Follow the [read-only assignment procedure](agents/workflow.md#read-only-assignments) to supply the diff as a file along with paths and trial results.

An unknown name in `tools` can make an agent stop responding. Check that your installed version recognizes the search and directory tools before relying on them. See [Antigravity subagents](https://antigravity.google/docs/subagents/).

## Verify the setup

Run the [setup checks](agents/workflow.md#maintain-this-setup). Where the CLI is installed, validate the plugin with `agy plugin validate .agents/plugins/smartflow-sandbox` and inspect agents with `agy agents`. Validation may not check tool names, so also ask `change-reviewer` to search for a known function and report its location. See [plugin authoring and validation](https://antigravity.google/docs/build-plugins).

[Adaptation source](provenance.md)
