"""Show time and tokens per agent in this project for Claude Code (default) or Codex.

Reads local session logs. Writes nothing and sends nothing. Both log formats are internal and can change.
Requires Python 3.11+.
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


def session_folder(folder, session):
    """Claude names the log folder after the directory where the session started, which can be outside the project."""
    if (folder / f"{session}.jsonl").is_file():
        return folder
    found = [project for project in folder.parent.iterdir() if (project / f"{session}.jsonl").is_file()]
    # Never guess between folders. Without exactly one, the missing log stops the report as before.
    return found[0] if len(found) == 1 else folder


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


def task_count(value):
    # JSON booleans are Python int subclasses, but never a token count.
    if type(value) is not int or value < 0:
        raise ValueError("invalid task token count")
    return value


def measure(agent, task, start, timeline, *, strict=False):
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
        values = (counts[name] for counts in usage.values() for name in names)
        return sum(task_count(value) if strict else (value or 0) for value in values)

    return Run(agent, task, start, seconds, pauses,
               tokens("input_tokens", "cache_creation_input_tokens"), tokens("cache_read_input_tokens"),
               tokens("output_tokens"))


def is_prompt(entry):
    """Tool results also appear as Claude user messages."""
    if entry["type"] != "user":
        return False
    content = entry["message"].get("content")
    return bool(content) and (isinstance(content, str) or
                              not any(block.get("type") == "tool_result" for block in content))


def load_runs(folder, since=None, session=None):
    if session is None:
        paths = sorted(folder.rglob("*.jsonl"))
    else:
        folder = session_folder(folder, session)
        paths = [folder / f"{session}.jsonl", *sorted((folder / session / "subagents").rglob("*.jsonl"))]
    # A resumed session copies its earlier entries to a new log. Both logs start with the same entry.
    merged = defaultdict(dict)
    agents, tasks = {}, {}
    for path in paths:
        entries = read_entries(path)
        if not entries:
            continue
        run = entries[0]["uuid"]
        merged[run].update((entry["uuid"], entry) for entry in entries)
        details = read_details(path)
        # Only one of the copies may have the details.
        agents[run] = agent_name(path, entries, details) or agents.get(run)
        tasks[run] = " ".join((details.get("description") or tasks.get(run, "")).split())
    runs, boundary = [], None
    for run, entries in merged.items():
        # A summary can be dated in the middle of a step. It neither starts a run nor ends a step.
        messages = [entry for entry in entries.values() if not entry.get("isCompactSummary")]
        if session is not None:
            messages = [entry for entry in messages if not entry.get("isMeta") and not entry.get("isSynthetic")]
        elif not any(entry["type"] == "assistant" for entry in messages):
            continue
        timeline = sorted(((datetime.fromisoformat(entry["timestamp"]), entry) for entry in messages),
                          key=lambda item: item[0])
        if session is not None:
            # Main log comes first. A worker from a past task can still be running.
            # Require a new assignment before including any work from that worker.
            prompts = [i for i, (time, entry) in enumerate(timeline)
                       if (boundary is None or time >= boundary) and is_prompt(entry)]
            if agents[run] == MAIN:
                if not prompts:
                    return []
                timeline = timeline[prompts[-1]:]
                boundary = timeline[0][0]
            elif boundary is not None and prompts:
                timeline = timeline[prompts[0]:]
            else:
                continue
            if not any(entry["type"] == "assistant" for _, entry in timeline):
                continue
        start = timeline[0][0].astimezone().date()
        if since is None or start >= since:
            runs.append(measure(agents[run] or "unnamed agent", tasks[run], start, timeline,
                                strict=session is not None))
    return runs


def codex_spawn(meta):
    source = meta.get("source")
    child = source.get("subagent") if isinstance(source, dict) else None
    spawn = child.get("thread_spawn", {}) if isinstance(child, dict) else {}
    return child, spawn


def codex_identity(meta):
    child, spawn = codex_spawn(meta)
    if not isinstance(spawn, dict):
        raise ValueError("invalid thread_spawn metadata")
    if not isinstance(meta.get("id"), str) or not meta["id"]:
        raise ValueError("invalid id in Codex metadata")
    for field in ("agent_role", "agent_path", "agent_nickname"):
        for value in (meta.get(field), spawn.get(field)):
            if value is not None and not isinstance(value, str):
                raise ValueError(f"invalid {field} in Codex metadata")
    role = meta.get("agent_role") or spawn.get("agent_role")
    path = meta.get("agent_path") or spawn.get("agent_path")
    nickname = meta.get("agent_nickname") or spawn.get("agent_nickname")
    if not (role or child or meta.get("parent_thread_id") or nickname or (path and path != "/root")):
        return MAIN, ""
    # Use agent metadata only. Prompts can include private project or user content.
    return role or "unnamed agent", path or nickname or meta["id"]


def codex_time(events, seconds):
    """Split one turn into disjoint intervals, even when several tools run together."""
    pending = {}
    previous = None
    pauses = 0
    for time, kind, call, name in sorted(events, key=lambda event: event[0]):
        if previous is not None:
            gap = (time - previous).total_seconds()
            step = "thinking"
            if pending:
                step = "tools" if any(pending.values()) else "waiting"
            if step != "waiting" and gap > LONGEST_STEP:
                step = "pause"
                pauses += 1
            seconds[step] += gap
        if kind in ("function_call", "custom_tool_call"):
            pending[call] = name not in ("request_user_input", "request_user_input_async")
        elif kind in ("function_call_output", "custom_tool_call_output"):
            pending.pop(call, None)
        previous = time
    return pauses


@dataclass
class CodexResponse:
    priority: tuple
    turn: str | datetime | None
    time: datetime
    usage: dict


class CodexThread:
    """Collect just usage and timing markers, merging copies by thread, turn and response ID."""

    def __init__(self, meta, start):
        self.id = meta["id"]
        self.start = start
        self.agent, self.task = codex_identity(meta)
        self.responses = {}
        self.response_roots = {}
        self.snapshots = []
        self.turns = defaultdict(dict)
        self.own_turns = set()
        self.inherited = set()
        self.roots = {}
        self.latest = None

    def read(self, records, history_start):
        turn = turn_start = None
        for index, entry in enumerate(records, start=1):
            kind, data = entry["type"], entry["payload"]
            if kind == "token_usage_record":
                owner_turn = data.get("turn_id") or turn
                if data["thread_id"] != self.id:
                    if owner_turn is not None:
                        self.inherited.add(owner_turn)
                    continue
                # Partial copies can omit the turn ID and even the surrounding turn events.
                # Prefer an explicit ID, then the closest preceding start in a copy of this response.
                response_id = data["response_id"]
                time = datetime.fromisoformat(entry["timestamp"])
                if data.get("turn_id"):
                    priority = (2,)
                elif turn is not None and turn_start <= time:
                    priority = (1, turn_start)
                else:
                    priority, owner_turn = (0,), None
                previous = self.responses.get(response_id)
                if previous is None or priority >= previous.priority:
                    self.responses[response_id] = CodexResponse(priority, owner_turn, time, data["usage"])
                if data.get("root_turn_id"):
                    self.response_roots[response_id] = data["root_turn_id"]
                continue
            elif kind in ("event_msg", "response_item"):
                kind = data.get("type")
            else:
                continue
            if kind not in ("task_started", "task_complete", "turn_aborted", "token_count",
                            "function_call", "function_call_output", "custom_tool_call", "custom_tool_call_output"):
                continue
            time = datetime.fromisoformat(entry["timestamp"])
            if kind == "task_started":
                turn_start = time
                turn = data.get("turn_id") or time
                if data.get("root_turn_id"):
                    self.roots[turn] = data["root_turn_id"]
                if self.latest is None or time >= self.latest[0]:
                    self.latest = time, turn
                # Some forks copy earlier turns into the new file with new record timestamps.
                started = data.get("started_at")
                inherited = index < history_start
                if started is not None:
                    inherited = started < int(self.start.timestamp())
                if inherited:
                    self.inherited.add(turn)
            if kind == "token_count" and data.get("info") and not self.responses:
                inherited = turn in self.inherited if turn is not None else index < history_start
                self.snapshots.append((time, inherited, data["info"]))
            if turn is not None:
                # Preserve insertion order for calls and outputs recorded in the same millisecond.
                self.turns[turn][time, kind, data.get("call_id"), data.get("name")] = None
            if kind in ("task_complete", "turn_aborted"):
                turn = None

    def resolve_responses(self):
        """Only attribute a response to a turn once all copies have been read."""
        for response_id, record in self.responses.items():
            turn = record.turn
            if turn is None:
                continue
            self.own_turns.add(turn)
            if turn in self.turns:
                self.turns[turn][record.time, "token_usage_record", None, None] = None
            # A partial copy can be the only source of the worker's root ID.
            # Never let a response move an older main turn into the latest task.
            if response_id in self.response_roots and (self.agent != MAIN or self.latest and turn == self.latest[1]):
                self.roots.setdefault(turn, self.response_roots[response_id])
        for turn in self.turns:
            self.roots.setdefault(turn, turn)

    def legacy_usage(self):
        """Cumulative counters on older forks can continue from the parent's last snapshot or restart."""
        baseline = first = latest = None
        for _, inherited, info in sorted(self.snapshots, key=lambda item: item[0]):
            if inherited:
                baseline = info["total_token_usage"]
            elif first is not None or info["total_token_usage"] != baseline:
                # The child can repeat the inherited count until its first model response.
                first = first or info
                latest = info["total_token_usage"]
        if first is None or baseline is None:
            return latest
        initial = first["total_token_usage"]
        keys = ("input_tokens", "cached_input_tokens", "output_tokens")
        if initial == first.get("last_token_usage") or any(initial[key] < baseline[key] for key in keys):
            return latest
        return {key: latest[key] - baseline[key] for key in keys}

    def measure(self, root=None):
        # A later aborted turn may have tool calls but no response or usage record.
        turns = self.turns.keys() - (self.inherited - self.own_turns)
        # Modern rollouts also repeat cumulative token_count events. Those can include parent usage.
        if root is not None:
            # Forks can repeat the entire parent's task, including its start event.
            turns = {turn for turn in self.own_turns if self.roots.get(turn) == root}
            usage = [record.usage for record in self.responses.values() if record.turn in turns]
            if not usage:
                return None
        elif self.responses:
            usage = [record.usage for record in self.responses.values()]
        else:
            counts = self.legacy_usage()
            if counts is None:
                return None
            usage = [counts]
        tokens = Counter()
        for counts in usage:
            for key in ("input_tokens", "cached_input_tokens", "output_tokens"):
                if root is not None:
                    task_count(counts[key])
                elif not isinstance(counts[key], int) or counts[key] < 0:
                    raise ValueError(f"invalid {key}")
                tokens[key] += counts[key]
            if counts["input_tokens"] < counts["cached_input_tokens"]:
                raise ValueError("cached input exceeds total input")
        seconds = Counter()
        pauses = sum(codex_time(self.turns[turn], seconds) for turn in turns)
        cached = tokens["cached_input_tokens"]
        return Run(self.agent, self.task, self.start.astimezone().date(), seconds, pauses,
                   tokens["input_tokens"] - cached, cached, tokens["output_tokens"])


def codex_records(file):
    for line in file:
        try:
            entry = json.loads(line)
        except ValueError:
            if not line.endswith(b"\n"):  # An active log can end mid-record, even on its first line.
                return
            raise
        if not isinstance(entry, dict):
            raise ValueError("invalid Codex record")
        if entry.get("type") in ("session_meta", "event_msg", "response_item", "token_usage_record"):
            if not isinstance(entry.get("payload"), dict):
                raise ValueError("invalid Codex record payload")
        yield entry


def read_codex_file(file, threads, since, session):
    records = codex_records(file)
    entry = next(records, None)
    if not entry or entry.get("type") != "session_meta":
        return
    meta = entry["payload"]
    if session is not None:
        _, spawn = codex_spawn(meta)
        parent = spawn.get("parent_thread_id") if isinstance(spawn, dict) else None
        if session not in (meta.get("id"), meta.get("session_id"), meta.get("parent_thread_id"), parent):
            return
    if not isinstance(meta.get("cwd"), str):
        raise ValueError("invalid session cwd")
    cwd = meta["cwd"].removeprefix("\\\\?\\")
    if Path(os.path.normpath(cwd)) != ROOT:
        return
    start = datetime.fromisoformat(meta["timestamp"])
    if since and start.astimezone().date() < since:
        return
    thread = threads.setdefault(meta["id"], CodexThread(meta, start))
    thread.read(records, meta.get("subagent_history_start_ordinal") or 0)


def load_codex_runs(home, since=None, session=None):
    try:
        from compression import zstd
    except ImportError:
        try:
            from backports import zstd
        except ImportError:
            zstd = None
    threads = {}
    skipped = False
    for folder in ("sessions", "archived_sessions"):
        for path in (home / folder).rglob("*.jsonl*"):
            if path.name.endswith(".jsonl.zst"):
                if zstd is None:
                    skipped = True
                    continue
                try:
                    with zstd.open(path, "rb") as file:
                        read_codex_file(file, threads, since, session)
                except (zstd.ZstdError, EOFError) as error:
                    raise ValueError(f"invalid compressed Codex log {path.name}") from error
            elif path.suffix == ".jsonl":
                with path.open("rb") as file:
                    read_codex_file(file, threads, since, session)
    if skipped:
        print("Skipped compressed Codex logs. Install backports.zstd or use Python 3.14+ to include them.",
              file=sys.stderr)
    for thread in threads.values():
        thread.resolve_responses()
    if session is None:
        return [run for thread in threads.values() if (run := thread.measure())]
    main = threads.pop(session, None)
    if main is None or main.agent != MAIN or not main.latest:
        return []
    root = main.roots[main.latest[1]]
    if not isinstance(root, str) or not root:
        return []
    workers = [thread for thread in threads.values() if thread.agent != MAIN]
    return [run for thread in [main, *workers] if (run := thread.measure(root))]


def format_table(header, rows):
    widths = [max(map(len, column)) for column in zip(header, *rows)]
    lines = []
    for first, *others in (header, *rows):
        lines.append("  ".join([first.ljust(widths[0]), *map(str.rjust, others, widths[1:])]))
    return "\n".join(lines)


def format_report(runs, client="Claude"):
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
    parts = [f"{client} agents in {ROOT.name} since {first}. Time in minutes, tokens in thousands.",
             format_table(header, rows)]
    tasks = sorted((run for run in runs if run.agent != MAIN), key=lambda run: -run.worked)[:5]
    if tasks:
        parts.append("Longest tasks\n" + "\n".join(
            f"{run.worked / 60:7,.1f} min {run.output / 1000:5,.0f}k output  {run.start}  {run.agent}: "
            f"{run.task or 'no description'}" for run in tasks))
    if client == "Codex":
        notes = ("Times are estimated from events within turns. Idle gaps between turns are excluded. "
                 "Tools can include waiting for approvals or other agents, so agent times can overlap.")
    else:
        notes = ("Tools can include waiting for your approval. Time spent waiting for your messages and answers, or for "
                 "background work, is left out.")
    pauses = sum(run.pauses for run in runs)
    if pauses:
        hours = sum(run.seconds["pause"] for run in runs) / 3600
        notes += (f"\nAlso left out: {pauses} pauses of more than {LONGEST_STEP // 60} minutes, "
                  f"{hours:.1f} hours in total.")
    return "\n\n".join([*parts, notes])


def task_report(folder, codex, session):
    variable = "CODEX_THREAD_ID" if codex else "CLAUDE_CODE_SESSION_ID"
    if session is None:
        session = os.environ.get(variable)
    if not session or not re.fullmatch(r"[a-zA-Z0-9_-]+", session):
        print(f"Task usage unavailable. Set {variable} or pass --session ID.", file=sys.stderr)
        return 1
    try:
        load = load_codex_runs if codex else load_runs
        runs = load(folder, session=session)
        if not runs or runs[0].agent != MAIN:
            print("Task usage unavailable. No matching prompt or turn with recorded usage.", file=sys.stderr)
            return 1
        # Use role names and local ordinals only. Agent paths and descriptions can contain task text.
        names = [run.agent if run.agent == MAIN or re.fullmatch(r"[\w.:-]+", run.agent)
                 else "unnamed agent" for run in runs]
        totals, seen = Counter(names), Counter()
        rows = []
        for name, run in zip(names, runs):
            seen[name] += 1
            label = f"{name} #{seen[name]}" if totals[name] > 1 else name
            rows.append([label, f"{run.worked:.1f}", str(run.new_input), str(run.cached_input), str(run.output)])
    except (OSError, EOFError, ValueError, TypeError, KeyError, AttributeError, OverflowError):
        # Automatic summaries must not echo log contents or paths from parser errors.
        print("Task usage unavailable. Cannot read the session or its usage records.", file=sys.stderr)
        return 1
    print("Task usage so far. Estimated active seconds can overlap. Tokens are exact counts.")
    print(format_table(["Agent", "Seconds", "New input", "Cached input", "Output"], rows))
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--codex", "--gpt", action="store_true", help="Report local Codex sessions")
    scope = parser.add_mutually_exclusive_group()
    scope.add_argument("--since", type=date.fromisoformat, metavar="YYYY-MM-DD",
                       help="Count only runs that started on or after this date")
    scope.add_argument("--task", action="store_true", help="Report the latest task in the current session")
    parser.add_argument("--session", metavar="ID", help="Override the current session for --task")
    args = parser.parse_args(argv)
    if args.session is not None and not args.task:
        parser.error("--session requires --task")
    client = "Codex" if args.codex else "Claude"
    folder = Path(os.environ.get("CODEX_HOME") or Path.home() / ".codex") if args.codex else log_folder()
    if args.task:
        return task_report(folder, args.codex, args.session)
    try:
        runs = load_codex_runs(folder, args.since) if args.codex else load_runs(folder, args.since)
    except KeyError as error:
        print(f"{client}'s log format has changed: {error} is missing.", file=sys.stderr)
        return 1
    except (OSError, EOFError, ValueError, TypeError) as error:
        print(f"Cannot read {client} logs: {error}", file=sys.stderr)
        return 1
    if not runs:
        print(f"No {client} runs found in {folder}" + (f" since {args.since}." if args.since else "."), file=sys.stderr)
        return 1
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(errors="replace")  # Task names can hold characters that the console lacks.
    print(format_report(runs, client))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
