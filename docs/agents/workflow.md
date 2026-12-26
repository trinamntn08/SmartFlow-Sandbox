# Shared agent workflow

This workflow adapts SmartSmash's delivery and review roles to SmartFlow Sandbox. [Repository rules](../../AGENTS.md) define ownership and checks. [Codex](../codex-setup.md), [Gemini](../gemini-setup.md) and [Claude Code](../claude-setup.md) use the same outcomes and role instructions.

## Implement a change

Start from the user's requested outcome and the current Git baseline. Identify the entry point: native workspace widget, embedded Qt host, native runner or Python registry. Read [host integration](../integration.md) for public interfaces and [verification](../verification.md) for existing behavior and evidence.

For each new feature or bug fix, the primary agent assigns a builder and a different read-only reviewer. Use separate subagents or separate agent sessions. Give builders exclusive paths and coordinate shared headers, schemas and workspace widget state before editing. For dependent changes or a handoff, keep one [task record](handoff_template.md). A small fix can use the task response to record the same evidence.

Follow the [shared TDD skill](../../.agents/skills/smartflow-sandbox-tdd/SKILL.md). Each builder demonstrates the expected failure before implementation, makes the test pass, refactors and returns the commands and results. The primary agent integrates the changes and runs final checks.

Use the existing CMake/CTest and Python commands in [README.md](../../README.md). UI work needs observation in the native application with an isolated data directory (`SMARTFLOW_TEST_DATA_DIR`). Packaging or SDK work also needs the installed runtime and external host checks. Record actual commands, results and unavailable checks; historical evidence is not evidence for a new change.

Update documentation when behavior, public interfaces, setup or commands change. Obtain [independent review](#review-a-change) of the integrated diff for every feature and fix. After verification and review, the primary agent follows the [Git workflow](../../AGENTS.md#git-and-scope) and reports the resulting behavior and material gaps.

## Review a change

Give `change-reviewer` the base commit, stable diff including new files, authors, acceptance criteria and test results. A contributor to the change, including its tests, must decline the review. The reviewer follows [smartflow-sandbox-review-change](../../.agents/skills/smartflow-sandbox-review-change/SKILL.md), stays read-only and reports defects with locations, triggers and impact.

Send findings back to the builder. Repeat verification and independent review on the corrected diff. Record who reviewed which revision and the outcome. If an independent session is unavailable, leave review pending with a handoff. Do not publish a feature or fix while review is pending.

## Maintain this setup

Change all four definitions of a role together: `.codex/agents/`, `.agents/plugins/smartflow-sandbox/agents/`, `.gemini/agents/` and `.claude/agents/`. Only client metadata and tools should differ. Keep shared skill metadata synchronized with the Claude wrappers. Frontmatter uses one JSON-compatible YAML value per line so the dependency-free checker can read it.

Run `python tools/check_agents.py` with Python 3.11+ and `git diff --check`. The checker verifies structure, role parity, shared TDD references, wrapper metadata and local Markdown link targets. It cannot verify runtime discovery, test order or who performed a review. Use the setup guides for client-specific discovery checks.

The [source checks workflow](../../.github/workflows/source-checks.yml) runs the agent setup and C++ header checks on Linux for pull requests and pushes to `main`. The agent check also verifies inline paths and globs in active setup guides, roles and skills. Historical records can cite old paths in prose.

| Instruction | Location |
| --- | --- |
| Rules shared across clients | `AGENTS.md` |
| Client settings and discovery | The client configuration and its setup guide |
| Role responsibilities | The matching role definitions in all four formats |
| Delivery, TDD and review steps | The shared skills in `.agents/skills/` |
| C++ conventions | `docs/coding-style.md` |
