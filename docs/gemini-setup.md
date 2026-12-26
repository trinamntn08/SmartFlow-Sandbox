# Gemini and Antigravity setup

Open the repository root and start a fresh session. [AGENTS.md](../AGENTS.md) is the shared source of project rules. [GEMINI.md](../GEMINI.md) imports it for Gemini CLI using `@./AGENTS.md`. See [Gemini context imports](https://geminicli.com/docs/cli/gemini-md/).

For each new feature or bug fix, assign a builder and a different read-only reviewer. Use separate subagents or separate agent sessions. The delivery and review workflows both use [smartflow-sandbox-tdd](../.agents/skills/smartflow-sandbox-tdd/SKILL.md) for test-first development and independent review.

## Gemini CLI

Project roles live in [.gemini/agents/](../.gemini/agents/): `ui-builder`, `domain-builder` and `change-reviewer`. They share names, descriptions and instructions with the other clients, with Gemini-specific tool names. Models inherit the main session. Use `/agents` to inspect available roles and `/memory show` to inspect loaded guidance. See [Gemini CLI subagents](https://geminicli.com/docs/core/subagents/).

The three workflows live in [.agents/skills/](../.agents/skills/). Use your client's skill discovery or open the requested skill file directly. See [Gemini skills](https://geminicli.com/docs/cli/skills/).

## Antigravity

The workspace plugin [.agents/plugins/smartflow-sandbox/](../.agents/plugins/smartflow-sandbox/plugin.json) contains the same three roles. Shared skills remain in `.agents/skills/`; Antigravity also reads root workspace guidance. See [customization discovery](https://antigravity.google/docs/customization-discovery/).

Inspect discovered customizations in a fresh session. Where the CLI is installed, validate the plugin with `agy plugin validate .agents/plugins/smartflow-sandbox` and inspect agents with `agy agents`. These are workspace roles intended for use in this checkout. See [plugin authoring and validation](https://antigravity.google/docs/build-plugins).

## Verify the setup

Run `python tools/check_agents.py` (Python 3.11+) and `git diff --check`. Assign a role its baseline, owned paths, acceptance criteria and [native checks](../AGENTS.md#checks). The reviewer has shell access for checks and is read-only by instruction; tool lists alone do not sandbox shell commands.

Gemini CLI and Antigravity were not available on PATH during integration on December 4, 2026. Runtime role, skill and context discovery remain unverified. [Adaptation source](provenance.md)
