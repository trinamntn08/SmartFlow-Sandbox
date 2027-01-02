# Shared agent workflow

## Choose the workflow

Use [AGENTS.md](../../AGENTS.md) for role selection and review triggers. Apply the smallest workflow that covers the request. Reassess whenever scope changes.

| Example | Action |
| --- | --- |
| Explain a system, module or code flow | Use [explain](../../.agents/skills/smartflow-sandbox-explain/SKILL.md) for a local interactive diagram by default when Archify is available. Honor text-only requests and save guides when asked. |
| Correct a README typo | Work alone and check wording, examples, links and whitespace. |
| Fix a private counting error | Use [implement](../../.agents/skills/smartflow-sandbox-implement/SKILL.md) with a regression test. |
| Add a routine feature across eight files | Implement it, then obtain [review](../../.agents/skills/smartflow-sandbox-review/SKILL.md) because of its size. |
| Keyboard focus remains uncertain | Use [test](../../.agents/skills/smartflow-sandbox-test/SKILL.md) with an independent tester. |
| Adjust a permission with complete test coverage | Obtain [review](../../.agents/skills/smartflow-sandbox-review/SKILL.md) even for a single line. |
| Migrate records with uncertain recovery | Assign both a tester and a separate reviewer. |
| Implement independent UI and data work | Agree on the contract, then [orchestrate](../../.agents/skills/smartflow-sandbox-orchestrate/SKILL.md) if splitting work helps. |

Only the primary agent delegates. When a worker is unavailable, the primary agent can implement directly. Never replace a restricted role with a writable worker. For a dependent task or handoff, use one [task record](handoff_template.md).

## Task worktrees

The primary agent manages checkout assignments for all writers. Planning, testing advice and read-only review need no lease. Before editing, inspect `git worktree list`, status, [overlap](#overlapping-tasks) and any [task record](handoff_template.md). Confirm the calling checkout is available to this session or use `--isolated` for a new task. Check for editors, builds and other writers outside the helper. A clean working tree alone cannot establish ownership.

Run the [helper](../../tools/task_worktree.py) from a checkout root with Python 3.11+ and Git 2.36+. For a new task, choose a unique task branch, matching the case of existing branch prefixes. Use the agreed revision or local default branch as the base. Local branches take precedence over same-named tags. Use a full commit ID for a pinned base.

```sh
python -B tools/task_worktree.py status
python -B tools/task_worktree.py acquire task/update-navigation --base main
```

Use the returned JSON `path` for all edits and checks. Each writer verifies its assigned path and branch before editing. Keep the returned `lease` for the primary agent. Only the primary agent performs Git writes. If allocation fails, inspect the reported checkout and stop affected edits until resolved. For revisions predating the helper, run lifecycle commands from the original checkout.

The helper prefers the calling checkout on the base branch, a detached checkout at the base commit or a released checkout. It reuses idle workers before creating a sibling under `../.worktrees/<repository>/worker-NN` relative to the primary checkout. It skips dirty, busy, locked or unexpectedly changed candidates and avoids switching across changes to `.gitignore`. Use `--isolated` to leave the calling checkout in place. The helper stores assignments in the common Git directory and serializes claims across sessions.

### Finish or resume

Wait for the assigned writer, builds and tests to stop. Run **one** of the following with the lease value from acquisition.

- Finished and clean, run `python -B tools/task_worktree.py release LEASE`. This makes the checkout available for another task and retains the branch and ignored build outputs.
- Unfinished or carrying edits, run `python -B tools/task_worktree.py pause LEASE`. Record the owner, branch, path and remaining work. This reserves the checkout for the same task.

After confirming the previous writer stopped, run `python -B tools/task_worktree.py acquire task/update-navigation --resume` with the exact local task branch name. Reconcile the task record, branch tip, index and existing edits. For an unmanaged checkout or new edits after release, confirm ownership and resume from its own root. An explicit pause allows handoff with edits from another checkout.

After interruption inspect `status` and Git state. An active lease persists until explicitly paused or released. Recover a lost lease from local status only after verifying ownership and stopped processes. If Git reports a clean tree but release fails, check `git ls-files -v`. Lowercase and `S` flags can hide edits and block automatic reuse. Pause the task to preserve these settings. Never take over by age, reset edits or force a switch. Leave manual worktree removal to an explicitly authorized cleanup because ignored files can be lost.

### Incremental builds

Follow [project guidance](project.md) for the toolchain, build and test commands. Keep build, install and generated outputs private to each worktree. Reuse compatible build directories across sequential tasks. Choose a separate directory for an incompatible generator or toolchain. Share project-approved compiler and package caches across worktrees. Before concurrent builds, check the `jobs` estimate from `status` and cap it further for memory and local limits. Serialize builds if resources are tight. See the [CMake example](../../tools/agent_config/README.md#reuse-compiled-objects).

### Branch and handoff examples

Keep changes that should land together on one task branch. Give each separately deliverable task its own branch. Reuse the checkout between sequential tasks.

| Situation | Example and action |
| --- | --- |
| One session, one simple task | Fix a README typo on one task branch and check the wording and diff. |
| One session, independent tasks | Finish the README fix, release its clean checkout and acquire a new branch for the CLI fix. |
| One session, related changes with one outcome | Keep a bug fix, its regression test and its documentation on one branch so they land together. |
| One session, separate tasks with a dependency | Add a CLI option, then teach another tool to use it. Use separate branches and base the second on the agreed commit that adds the option. |
| Different sessions, independent tasks | Let one session update navigation while another fixes exports. Give each its own worktree and branch. |
| Different sessions, the same task | Keep one writer and give any read-only reviewer a fixed snapshot. After the first writer stops, an authorized successor can take over the existing worktree, branch and task record. |
| Different sessions, overlapping tasks | If two tasks change the same API, agree on a contract owner and an order before editing it. Keep separate branches and worktrees. Start dependent work from the agreed commit. |

## Overlapping tasks

Compare planned paths, shared contracts and generated outputs with other local worktrees and the team task or pull request records available to you. The worktree list only covers this local repository. Record the owner, scope and any dependency where collaborators can see them.

- Continue independent work in separate worktrees.
- For shared files or contracts, agree on exclusive paths or assign one owner and sequence the dependent work. Base a dependent task on the agreed commit. If ownership or order is unresolved, pause overlapping edits and continue any independent work.
- During authorized integration, resolve conflicts in the assigned worktree with the affected owners. Resolve shared template changes at the source, regenerate affected outputs, and run affected checks on the combined change. Apply the review rules to the integrated diff.

## Read-only assignments

Use a fresh session for each independent assignment. Put everything in one brief. A missing fact costs another session. Provide the stable candidate, expected behavior, relevant paths and verification evidence, or the [task record](handoff_template.md) that holds them. Keep client restrictions active.

- **Codex** requires a signed-in CLI, Python 3.11+ and MXC on Windows. From the project root run `python -B tools/run_read_only.py --usage tester "Design trials for the affected behavior."` or `python -B tools/run_read_only.py --usage reviewer "Review the staged diff against HEAD and supplied evidence."` Include the actual scope and evidence in the assignment. Keep restricted profiles outside the writable agents directory.
- **Claude Code** requires trusted workspace hooks and Python on PATH. The [command guard](../../tools/review_git.py) permits one Git inspection at a time and refuses paths that a `Read` rule denies. It cannot hide such a file from the diff of a whole commit, so keep secrets out of history. Stop if hooks are disabled.
- **Antigravity** restricts tools to reading, searching and reporting. Supply a complete diff file including new files.

## Exploratory testing

Use a noncontributing tester, who states the passing result of each trial. The primary agent runs builds, UI actions and checks requiring writes on disposable inputs. When a result is unclear, return the steps, observations and limits for assessment. Follow the [testing guide](testing.md). If a tester is unavailable, label self-checks and report the gap. Required review still applies.

## Review a change

Send a noncontributing reviewer the final diff including new files and the [task record](handoff_template.md). It holds the baseline, authors, acceptance criteria, the failing test with its passing rerun, results and gaps. Leave out implementation rationale. The reviewer must decline if they authored tests, code or integration changes. Switching roles within one session cannot establish independence.

Return findings to the owner. After corrections repeat affected checks. A fresh reviewer then checks the earlier findings and the correction. Review the complete diff again when a correction touches a review trigger. After two unsuccessful rounds, report unresolved findings and involve the user if a decision is needed. The review requirement still applies. Record the reviewer, revision and outcome. When required review is unavailable, leave a handoff with review pending and do not publish.

## Report task usage

Skip automatic usage reports for routine solo work. For a multi-agent task, include one compact summary with elapsed or estimated active time and new input, cached input and output tokens. For benchmarks or on request, show each agent separately.

- Codex uses `python -B tools/agent_usage.py --codex --task`. Include each separate launcher's usage line once.
- Claude Code uses `python -B tools/agent_usage.py --task`, including subagents.
- Antigravity uses client measurements.

Run once before replying. Mark missing measurements unavailable. Times can overlap. Do not sum active times or share raw prompts, logs or session identifiers.

## Maintain this setup

Follow the [shared configuration procedure](../../tools/agent_config/README.md). In a pinned project run `python -B tools/agent_config/verify.py`. Change shared rules in the source template and update projects through reviewed snapshots. Keep role text identical across clients and leave model selection to the client. Preserve local settings and apply [formatting checks](../../tools/agent_config/README.md#format-c-code) to changed C++ lines.
