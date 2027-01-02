## Working rules

Work solo by default. Keep planning and reviews read-only. Before edits, the primary checks [overlap](docs/agents/workflow.md#overlapping-tasks) and [acquires a task branch](docs/agents/workflow.md#task-worktrees) via [task_worktree.py](tools/task_worktree.py). Keep one writer per worktree. Pause unfinished tasks. Release clean checkouts for reuse. Only the primary delegates, integrates, runs final [checks](#{{checks}}) and performs authorized [Git operations](#{{git}}). Push only authorized task branches. Merging into main requires separate authorization and the pushed task branch.

- [implement](.agents/skills/{{slug}}-implement/SKILL.md) features and fixes. Demonstrate the expected test failure first, then pass the same test and refactor.
- [test](.agents/skills/{{slug}}-test/SKILL.md) uncertain behavior. Assign an independent read-only `tester` when important uncertainty remains after routine checks.
- [review](.agents/skills/{{slug}}-review/SKILL.md) the integrated diff and evidence. Require an independent read-only `reviewer` for any risk below or when the diff exceeds five files or 200 changed lines. Exclude generated files from size counts. Otherwise reread the diff against the acceptance criteria and report no independent review.
- [orchestrate](.agents/skills/{{slug}}-orchestrate/SKILL.md) dependent work, parallel assignments and handoffs. Delegate to a `developer` only when parallelism, isolation or better results outweigh briefing and integration costs.
- [explain](.agents/skills/{{slug}}-explain/SKILL.md) system architecture, modules and code flows. When available, use Archify by default for local interactive diagrams. Honor text-only requests and save guides on request.

Reassess risk as work evolves. Require review regardless of size for changes to security or permissions, data storage or recovery, public contracts or file formats, concurrency or process control, module responsibilities or dependencies, agent safeguards or delegation. Include uncertain significant impacts. Never publish while required review is pending.

Use [restricted sessions](docs/agents/workflow.md#read-only-assignments) for testers and reviewers. Preserve user edits, credentials and local settings. Report checks, results and gaps. Add [usage](docs/agents/workflow.md#report-task-usage) for multi-agent work, benchmarks or on request.
