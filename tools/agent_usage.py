"""Show the time and tokens that each Claude Code agent used in this project.

Reads the session logs that Claude Code keeps on this machine. Writes nothing and sends nothing. The log format is
internal to Claude Code, so an update can break this report. Requires Python 3.11+.
"""

import argparse
from collections import Counter, defaultdict
from dataclasses import dataclass
from datetime import date, datetime
import json
import os
from pathlib import Path
import re
from statistics import median
import sys


ROOT = Path(__file__).resolve().parents[1]
MAIN = "main session"
# The log cannot tell a sleeping computer from work. Claude stops a foreground command after 10 minutes.
LONGEST_STEP = 600
# These tools wait for an answer from the user.
QUESTIONS = {"AskUserQuestion", "ExitPlanMode"}


@dataclass
class Run:
    agent: str
    task: str
    start: date
    seconds: Counter
    pauses: int
    new_input: int
    cached_input: int
    output: int

    @property
    def worked(self):
        return self.seconds["thinking"] + self.seconds["tools"]


def log_folder():
    config = Path(os.environ.get("CLAUDE_CONFIG_DIR") or Path.home() / ".claude")
    return config / "projects" / re.sub(r"[^A-Za-z0-9]", "-", str(ROOT))


def read_entries(path):
    """Return the prompts, replies and tool results of one log."""
    entries = []
    # A running session can leave an unfinished last line, even inside a character.
    with path.open(encoding="utf-8", errors="replace") as file:
        for line in file:
            try:
                entry = json.loads(line)
            except ValueError:
                continue
            if entry.get("type") in ("user", "assistant"):
                entries.append(entry)
    return entries


def read_details(path):
    """Return the task name and agent type that Claude saves next to the log of an agent."""
    try:
        return json.loads(path.with_name(path.stem + ".meta.json").read_text(encoding="utf-8"))
    except (FileNotFoundError, ValueError):
        return {}


def agent_name(path, entries, details):
    if "subagents" not in path.parts:
        return MAIN
    names = (entry.get("attributionAgent") for entry in entries)
    return next(filter(None, names), None) or details.get("agentType")


def measure(agent, task, start, timeline):
    """Add up one run. Each gap between two entries belongs to the step that ended it."""
    seconds, tools, usage = Counter(), {}, {}
    pauses, previous = 0, timeline[0][0]
    for time, entry in timeline:
        content = entry["message"].get("content")
        blocks = content if isinstance(content, list) else []
        results = [tools.get(block["tool_use_id"]) for block in blocks if block.get("type") == "tool_result"]
        if entry["type"] == "assistant":
            step = "thinking"
            # One reply can span several entries that repeat its usage.
            usage[entry["message"]["id"]] = entry["message"]["usage"]
            tools.update((block["id"], block["name"]) for block in blocks if block.get("type") == "tool_use")
        else:
            step = "tools" if results and results[0] not in QUESTIONS else "waiting"
        gap, previous = (time - previous).total_seconds(), time
        if step != "waiting" and gap > LONGEST_STEP:
            step = "pause"
            pauses += 1
        seconds[step] += gap

    def tokens(*names):
        # A renamed field must stop the report. It would otherwise show as zero.
        return sum(counts[name] or 0 for counts in usage.values() for name in names)

    return Run(agent, task, start, seconds, pauses,
               tokens("input_tokens", "cache_creation_input_tokens"), tokens("cache_read_input_tokens"),
               tokens("output_tokens"))


def load_runs(folder, since=None):
    # A resumed session copies its earlier entries to a new log. Both logs start with the same entry.
    merged = defaultdict(dict)
    agents, tasks = {}, {}
    for path in sorted(folder.rglob("*.jsonl")):
        entries = read_entries(path)
        if not entries:
            continue
        run = entries[0]["uuid"]
        merged[run].update((entry["uuid"], entry) for entry in entries)
        details = read_details(path)
        # Only one of the copies may have the details.
        agents[run] = agent_name(path, entries, details) or agents.get(run)
        tasks[run] = " ".join((details.get("description") or tasks.get(run, "")).split())
    runs = []
    for run, entries in merged.items():
        # A summary can be dated in the middle of a step. It neither starts a run nor ends a step.
        messages = [entry for entry in entries.values() if not entry.get("isCompactSummary")]
        if not any(entry["type"] == "assistant" for entry in messages):
            continue
        timeline = sorted(((datetime.fromisoformat(entry["timestamp"]), entry) for entry in messages),
                          key=lambda item: item[0])
        start = timeline[0][0].astimezone().date()
        if since is None or start >= since:
            runs.append(measure(agents[run] or "unnamed agent", tasks[run], start, timeline))
    return runs


def format_table(header, rows):
    widths = [max(map(len, column)) for column in zip(header, *rows)]
    lines = []
    for first, *others in (header, *rows):
        lines.append("  ".join([first.ljust(widths[0]), *map(str.rjust, others, widths[1:])]))
    return "\n".join(lines)


def format_report(runs):
    agents = defaultdict(list)
    for run in runs:
        agents[run.agent].append(run)
    output = {agent: sum(run.output for run in group) for agent, group in agents.items()}
    rows = []
    for agent in sorted(agents, key=output.get, reverse=True):
        group = agents[agent]
        seconds = (median(run.worked for run in group), sum(run.seconds["thinking"] for run in group),
                   sum(run.seconds["tools"] for run in group))
        tokens = sum(run.new_input for run in group), sum(run.cached_input for run in group), output[agent]
        share = 100 * output[agent] / (sum(output.values()) or 1)
        rows.append([agent, str(len(group)), *(f"{value / 60:,.1f}" for value in seconds),
                     *(f"{value / 1000:,.0f}" for value in tokens), f"{share:.0f}%"])
    header = ["Agent", "Runs", "Typical run", "Thinking", "Tools", "New input", "Cached input", "Output",
              "Output share"]
    first = min(run.start for run in runs)
    parts = [f"Claude agents in {ROOT.name} since {first}. Time in minutes, tokens in thousands.",
             format_table(header, rows)]
    tasks = sorted((run for run in runs if run.agent != MAIN), key=lambda run: -run.worked)[:5]
    if tasks:
        parts.append("Longest tasks\n" + "\n".join(
            f"{run.worked / 60:7,.1f} min {run.output / 1000:5,.0f}k output  {run.start}  {run.agent}: "
            f"{run.task or 'no description'}" for run in tasks))
    notes = ("Tools can include waiting for your approval. Time spent waiting for your messages and answers, or for "
             "background work, is left out.")
    pauses = sum(run.pauses for run in runs)
    if pauses:
        hours = sum(run.seconds["pause"] for run in runs) / 3600
        notes += (f"\nAlso left out: {pauses} pauses of more than {LONGEST_STEP // 60} minutes, "
                  f"{hours:.1f} hours in total.")
    return "\n\n".join([*parts, notes])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--since", type=date.fromisoformat, metavar="YYYY-MM-DD",
                        help="Count only runs that started on or after this date")
    args = parser.parse_args(argv)
    folder = log_folder()
    try:
        runs = load_runs(folder, args.since)
    except KeyError as error:
        print(f"Claude's log format has changed: {error} is missing.", file=sys.stderr)
        return 1
    if not runs:
        print(f"No Claude runs found in {folder}" + (f" since {args.since}." if args.since else "."), file=sys.stderr)
        return 1
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(errors="replace")  # Task names can hold characters that the console lacks.
    print(format_report(runs))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
