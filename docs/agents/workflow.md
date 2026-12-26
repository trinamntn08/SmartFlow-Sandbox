# Shared agent workflow

This workflow adapts SmartSmash's delivery and review roles to SmartFlow Sandbox. [Repository rules](../../AGENTS.md) define ownership and checks. [Codex](../codex-setup.md), [Gemini](../gemini-setup.md) and [Claude Code](../claude-setup.md) use the same outcomes and role instructions.

## Implement a change

Start from the user's requested outcome and the current Git baseline. Identify the entry point: native workspace widget, embedded Qt host, native runner or Python registry. Read [host integration](../integration.md) for public interfaces and [verification](../verification.md) for existing behavior and evidence.

For work spanning dependent changes, keep the acceptance criteria, ownership and progress in a task record based on [handoff_template.md](handoff_template.md). Small fixes need no separate plan. Give delegated workers exclusive paths and coordinate shared headers, schemas and workspace widget state before editing. The primary agent integrates their results and runs final checks.

Use the existing CMake/CTest and Python commands in [README.md](../../README.md). UI work needs observation in the native application with an isolated data directory (`SMARTFLOW_TEST_DATA_DIR`). Packaging or SDK work also needs the installed runtime and external host checks. Record actual commands, results and unavailable checks; historical evidence is not evidence for a new change.

Update documentation when behavior, public interfaces, setup or commands change. Review the final diff, including new files, and report the resulting behavior and material gaps. After verification, the primary agent commits the completed task, verifies the destination and commits to be published, pushes promptly, and merges to `main`. When already on `main`, push the commit to `main`; no separate merge is needed. Preserve unrelated edits and remote work, and report a blocker if publication or merge cannot be completed safely. Newer user instructions and repository protections take precedence.

## Review a change

Supply `change-reviewer` with the baseline, assigned diff, acceptance criteria and available evidence. The reviewer follows [smartflow-sandbox-review-change](../../.agents/skills/smartflow-sandbox-review-change/SKILL.md), stays read-only and reports concrete defects with locations, triggers and impact. Keep integration and corrections with the primary agent.

## Maintain this setup

Change all four definitions of a role together: `.codex/agents/`, `.agents/plugins/smartflow-sandbox/agents/`, `.gemini/agents/` and `.claude/agents/`. Only client metadata and tools should differ. Keep shared skill metadata synchronized with the Claude wrappers. Frontmatter uses one JSON-compatible YAML value per line so the dependency-free checker can read it.

Run `python tools/check_agents.py` with Python 3.11+ and `git diff --check`. The checker verifies structure, role parity, wrapper metadata and local Markdown link targets. It does not launch clients or prove their runtime discovery. Use the setup guides for client-specific discovery checks.

The [source checks workflow](../../.github/workflows/source-checks.yml) runs the agent setup and C++ header checks on Linux for pull requests and pushes to `main`. The agent check also verifies inline paths and globs in active setup guides, roles and skills. Historical records can cite old paths in prose.

| Instruction | Location |
| --- | --- |
| Rules shared across clients | `AGENTS.md` |
| Client settings and discovery | The client configuration and its setup guide |
| Role responsibilities | The matching role definitions in all four formats |
| Delivery and review steps | The shared skills in `.agents/skills/` |
| C++ conventions | `docs/coding-style.md` |
