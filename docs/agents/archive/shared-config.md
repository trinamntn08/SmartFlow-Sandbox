# Shared agent configuration

## Outcome and scope

Maintain the roles, tool lists, skills, shared workflow, handoff template and checks in one directory in SmartFlow-Sandbox. Keep both projects usable from ordinary checkouts, including offline. Each repository retains its own paths, build instructions, compatibility requirements, credentials policy and publication rules.

## Steps and ownership

The primary agent owns the shared templates, repository instructions, local profiles, generated files and integration. The generator builder owns the Python renderer and its tests. A separate reviewer checks both integrated diffs before publication.

## Verification and handoff

The clean starting points were SmartFlow-Sandbox at `1b162b8` and SmartSmash at `b26d715`. Both setup checks passed, along with 16 and 18 checker tests respectively. The integration branch is `codex/share-agent-config`.

The generator tests initially caught unchanged outputs, missing templates going undetected, redirected output paths and potential overwrites of local instructions. The checker accepted a missing role section, an invalid checks anchor and followed links in locally excluded notes. After corrections, all eight generator tests and all 20 setup tests in each repository passed. The [maintenance procedure](../workflow.md#maintain-this-setup) gives the commands.

In disposable checkouts of the staged files, a single role edit changed exactly eight definitions across the two repositories. The second generation reported zero differences. Local instructions, profiles and permissions stayed intact. Codex found all roles and skills, Gemini CLI listed all four skills, and Claude Code validated both directories in each project. Antigravity received static checks only. No app behavior changed.
