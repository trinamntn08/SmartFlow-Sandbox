"""Run the usage report on small, made-up Claude logs."""

from datetime import datetime, timedelta, timezone
import io
import itertools
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import agent_usage


START = datetime(2026, 12, 10, 12, tzinfo=timezone.utc)
NUMBERS = itertools.count()


def entry(kind, minute, content, **fields):
    time = (START + timedelta(minutes=minute)).isoformat().replace("+00:00", "Z")
    message = {"role": kind, "content": content, **fields.pop("message", {})}
    return {"type": kind, "uuid": f"entry-{next(NUMBERS)}", "timestamp": time, "message": message, **fields}


def prompt(minute, **fields):
    return entry("user", minute, "Go", **fields)


def reply(minute, message, tool=None, output=1000, **fields):
    """Each reply uses 2,000 new input tokens, 3,000 cached ones and 1,000 output tokens by default."""
    content = [{"type": "tool_use", "id": f"use-{tool}", "name": tool}] if tool else [{"type": "text", "text": "Hi"}]
    usage = {"input_tokens": 500, "cache_creation_input_tokens": 1500, "cache_read_input_tokens": 3000,
             "output_tokens": output}
    return entry("assistant", minute, content, message={"id": message, "usage": usage}, **fields)


def result(minute, tool):
    return entry("user", minute, [{"type": "tool_result", "tool_use_id": f"use-{tool}", "content": "Done"}])


class UsageReport(unittest.TestCase):
    def setUp(self):
        base = Path(self.enterContext(tempfile.TemporaryDirectory())).resolve()
        # Restoring os.environ in place can drop empty variables inherited by child processes on Windows.
        self.enterContext(patch.object(os, "environ", {**os.environ, "CLAUDE_CONFIG_DIR": str(base / "claude")}))
        self.enterContext(patch.object(agent_usage, "ROOT", base / "My_project"))
        folder = re.sub(r"[^A-Za-z0-9]", "-", str(base / "My_project"))
        self.logs = base / "claude/projects" / folder

    def log(self, name, *entries, meta=None):
        path = self.logs / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("".join(json.dumps(item) + "\n" for item in entries), encoding="utf-8")
        if meta is not None:
            path.with_name(path.stem + ".meta.json").write_text(json.dumps(meta), encoding="utf-8")
        return path

    def report(self, *args, code=0):
        with patch("sys.stdout", new_callable=io.StringIO) as output, \
                patch("sys.stderr", new_callable=io.StringIO) as errors:
            self.assertEqual(agent_usage.main(list(args)), code, errors.getvalue())
        return output.getvalue() + errors.getvalue()

    def rows(self, *args):
        """Return the columns after the agent name, by agent."""
        table = self.report(*args).split("\n\n")[1]
        rows = [re.split(r"\s{2,}", line.strip()) for line in table.splitlines()[1:]]
        return {name: columns for name, *columns in rows}

    def test_task_uses_latest_prompt_and_only_its_agents(self):
        os.environ["CLAUDE_CODE_SESSION_ID"] = "private"
        self.log("private.jsonl", prompt(0), reply(1, "old"), prompt(5), reply(6, "a", "Read"),
                 result(7, "Read"), prompt(7, isCompactSummary=True), prompt(7, isMeta=True),
                 reply(8, "b", output=31))
        self.log("other.jsonl", prompt(6), reply(7, "concurrent"))
        self.log("other/subagents/agent-x.jsonl", prompt(6), reply(7, "x", attributionAgent="wrong"))
        self.log("private/subagents/agent-old.jsonl", prompt(1), reply(7, "old", attributionAgent="stale"))
        for i in (1, 2):
            self.log(f"private/subagents/agent-{i}.jsonl", prompt(6), reply(7, f"w{i}", output=i),
                     meta={"agentType": "Explore", "description": "private text"})
        report = self.report("--task")
        self.assertRegex(report, r"main session\s+180.0\s+4000\s+6000\s+1031")
        self.assertRegex(report, r"Explore #1\s+60.0\s+2000\s+3000\s+1\b")
        self.assertRegex(report, r"Explore #2\s+60.0\s+2000\s+3000\s+2\b")
        self.assertNotRegex(report, "private|stale|wrong|Longest tasks")
        self.assertNotIn("Explore", self.report("--task", "--session", "other"))

    def test_task_does_not_guess_session_or_reuse_past_counts(self):
        os.environ.pop("CLAUDE_CODE_SESSION_ID", None)
        self.log("one.jsonl", prompt(0), reply(1, "old"), prompt(3))
        self.assertIn("CLAUDE_CODE_SESSION_ID", self.report("--task", code=1))
        for session in ("one", "missing", "../outside", ""):
            with self.subTest(session=session):
                self.assertIn("unavailable", self.report("--task", "--session", session, code=1))

    def test_task_finds_session_started_in_another_folder(self):
        # Claude names the log folder after the directory where the session started, here the parent of the project.
        self.log("one/subagents/agent-x.jsonl", prompt(0), reply(1, "x", attributionAgent="wrong"))
        self.logs = self.logs.with_name(re.sub(r"[^A-Za-z0-9]", "-", str(agent_usage.ROOT.parent)))
        self.log("one.jsonl", prompt(0), reply(1, "m"))
        self.log("one/subagents/agent-a.jsonl", prompt(0), reply(2, "a"), meta={"agentType": "Explore"})
        report = self.report("--task", "--session", "one")
        self.assertRegex(report, r"main session\s+60.0\s+2000\s+3000\s+1000")
        self.assertRegex(report, r"Explore\s+120.0\s+2000\s+3000\s+1000")
        self.assertNotIn("wrong", report)

    def test_task_prefers_project_folder_and_does_not_guess_between_others(self):
        project = self.logs
        self.log("own.jsonl", prompt(0), reply(1, "own", output=9))
        for name in ("first", "second"):
            self.logs = project.with_name(name)
            self.log("one.jsonl", prompt(0), reply(1, name))
        self.log("own.jsonl", prompt(0), reply(1, "copy"))
        self.assertRegex(self.report("--task", "--session", "own"), r"main session\s+60.0\s+2000\s+3000\s+9\b")
        self.assertIn("unavailable", self.report("--task", "--session", "one", code=1))

    def test_task_session_cannot_name_a_path_or_pattern(self):
        self.logs = self.logs.with_name("elsewhere")
        path = self.log("one.jsonl", prompt(0), reply(1, "m"))
        for session in ("*", "o?e", "[o]ne", "..", "../elsewhere/one", "elsewhere/one", "..\\elsewhere\\one",
                        str(path.with_suffix("")), "one.jsonl/../one", "one\n"):
            with self.subTest(session=session):
                self.assertIn("pass --session ID", self.report("--task", "--session", session, code=1))

    def test_task_injected_context_does_not_interrupt_time(self):
        self.log("one.jsonl", prompt(0), prompt(.25, isMeta=True), prompt(.75, isSynthetic=True), reply(1, "r"))
        self.assertRegex(self.report("--task", "--session", "one"), r"main session\s+60\.0\s+2000\s+3000\s+1000")

    def test_task_invalid_counts(self):
        for key, value in (("output_tokens", -1), ("input_tokens", None),
                           ("cache_creation_input_tokens", False), ("cache_read_input_tokens", 0.5)):
            with self.subTest(field=key):
                message = reply(1, "m")
                message["message"]["usage"][key] = value
                self.log("one.jsonl", prompt(0), message)
                self.assertIn("unavailable", self.report("--task", "--session", "one", code=1))
        self.log("one.jsonl", prompt(0), reply(1, "m", output=None))
        self.assertEqual(self.rows()["main session"][6], "0")

    def test_time_and_tokens(self):
        # The first reply is logged on two lines, one for each tool. Its tokens count once.
        self.log("one.jsonl", prompt(0), reply(2, "m1", "Bash"), reply(3, "m1", "Read"),
                 result(6, "Bash"), result(6.5, "Read"), reply(8, "m2"))
        self.assertEqual(self.rows(), {"main session": ["1", "8.0", "4.5", "3.5", "4", "6", "2", "100%"]})

    def test_agents_are_sorted_by_output(self):
        self.log("one.jsonl", prompt(0), reply(1, "m1"))
        for name, minutes in (("a", 2), ("b", 4), ("c", 9)):
            self.log(f"one/subagents/agent-{name}.jsonl", prompt(0),
                     reply(minutes, name, attributionAgent="ui-developer"))
        rows = self.rows()
        self.assertEqual(list(rows), ["ui-developer", "main session"])
        self.assertEqual(rows["ui-developer"], ["3", "4.0", "15.0", "0.0", "6", "9", "3", "75%"])

    def test_agent_names(self):
        self.log("one/subagents/agent-a.jsonl", prompt(0), reply(1, "a", attributionAgent="change-reviewer"),
                 meta={"finished": True})
        self.log("one/subagents/agent-b.jsonl", prompt(0), reply(1, "b"), meta={"agentType": "Explore"})
        self.log("one/subagents/agent-c.jsonl", prompt(0), reply(1, "c"))
        self.assertEqual(set(self.rows()), {"change-reviewer", "Explore", "unnamed agent"})

    def test_resumed_copy_keeps_the_agent_name(self):
        # Only one of the two copies has the full details, and either can be read last.
        for full, short in (("one", "two"), ("two", "one")):
            with self.subTest(full=full):
                run = [prompt(0), reply(1, "a")]
                self.log(f"{full}/subagents/agent-a.jsonl", *run, meta={"agentType": "Explore", "description": "Find"})
                self.log(f"{short}/subagents/agent-a.jsonl", *run, meta={"finished": True, "stoppedForCopy": True})
                self.assertEqual(list(self.rows()), ["Explore"])
                self.assertIn("Explore: Find", self.report())

    def test_resumed_session_counts_once(self):
        # Claude copies the earlier entries into the new log when a session is resumed.
        start = [prompt(0), reply(1, "m1")]
        agent = [prompt(0), reply(3, "a1", attributionAgent="ui-developer")]
        self.log("one.jsonl", *start, reply(2, "m2"))
        self.log("two.jsonl", *start, prompt(5), reply(6, "m3"))
        self.log("one/subagents/agent-a.jsonl", *agent, meta={"finished": True, "stoppedForCopy": True})
        self.log("two/subagents/agent-a.jsonl", *agent, meta={"agentType": "ui-developer", "description": "Panel"})
        rows = self.rows()
        self.assertEqual(rows["main session"][:3], ["1", "3.0", "3.0"])
        self.assertEqual(rows["main session"][6], "3")
        self.assertEqual(rows["ui-developer"][:2], ["1", "3.0"])
        self.assertEqual(self.report().count("Panel"), 1)

    def test_waiting_for_a_person_is_not_work(self):
        self.log("one.jsonl", prompt(0), reply(1, "m1", "AskUserQuestion"), result(6, "AskUserQuestion"),
                 reply(7, "m2", "ExitPlanMode"), result(9, "ExitPlanMode"), reply(10, "m3"),
                 prompt(18), reply(19, "m4"))
        self.assertEqual(self.rows()["main session"][1:4], ["4.0", "4.0", "0.0"])

    def test_long_pauses_are_left_out_and_reported(self):
        self.log("one.jsonl", prompt(0), reply(10, "m1", "Bash"), result(20, "Bash"),
                 reply(80, "m2", "Bash"), result(110, "Bash"), prompt(300))
        self.assertEqual(self.rows()["main session"][1:4], ["20.0", "10.0", "10.0"])
        self.assertIn("2 pauses of more than 10 minutes, 1.5 hours in total", self.report())

    def test_entries_are_ordered_by_time(self):
        # Two copies of a session can both continue, so their entries alternate.
        start = [prompt(0), reply(1, "m1", "Bash")]
        self.log("one.jsonl", *start, result(4, "Bash"), reply(6, "m2"))
        self.log("two.jsonl", *start, result(3, "Bash"), reply(5, "m3"))
        self.assertEqual(self.rows()["main session"][:4], ["1", "6.0", "3.0", "3.0"])

    def test_summary_of_a_long_session_is_not_work(self):
        # It is dated earlier than the message logged above it.
        self.log("one.jsonl", prompt(0), reply(1, "m1"), prompt(60), prompt(5, isCompactSummary=True), reply(61, "m2"))
        self.assertEqual(self.rows()["main session"][1:4], ["2.0", "2.0", "0.0"])
        self.assertNotIn("pauses", self.report())

    def test_summary_does_not_interrupt_a_step(self):
        # Claude can write the summary while a command still runs, or between two replies.
        self.log("one.jsonl", prompt(0), reply(1, "m1", "Bash"), result(5, "Bash"), prompt(4, isCompactSummary=True),
                 reply(6, "m2"), prompt(8, isCompactSummary=True), reply(9, "m3"))
        self.assertEqual(self.rows()["main session"][1:4], ["9.0", "5.0", "4.0"])

    def test_since(self):
        self.log("old.jsonl", prompt(0), reply(1, "m1"))
        start = prompt(3 * 1440)
        self.log("new.jsonl", start, reply(3 * 1440 + 2, "m2"))
        local_date = datetime.fromisoformat(start["timestamp"]).astimezone().date().isoformat()
        self.assertEqual(self.rows()["main session"][0], "2")
        self.assertEqual(self.rows("--since", local_date)["main session"][:2], ["1", "2.0"])
        self.assertIn(local_date, self.report("--since", "2026-12-12"))
        with self.assertRaises(SystemExit) as stop, patch("sys.stderr", new_callable=io.StringIO):
            agent_usage.main(["--since", "yesterday"])
        self.assertEqual(stop.exception.code, 2)

    def test_since_skips_incompatible_usage_in_older_runs(self):
        old = reply(1, "m1")
        del old["message"]["usage"]["output_tokens"]
        self.log("old.jsonl", prompt(0), old)
        self.log("new.jsonl", prompt(0, isCompactSummary=True), prompt(3 * 1440), reply(3 * 1440 + 2, "m2"))
        self.assertIn("format has changed: 'output_tokens'", self.report("--since", "2026-12-10", code=1))
        self.assertEqual(self.rows("--since", "2026-12-12")["main session"][:2], ["1", "2.0"])

    def test_longest_tasks(self):
        for minute in range(1, 8):
            self.log(f"one/subagents/agent-{minute}.jsonl", prompt(0),
                     reply(minute, f"m{minute}", attributionAgent="ui-developer"),
                     meta={"agentType": "ui-developer", "description": f"Task {minute}"})
        tasks = re.findall(r"Task \d", self.report())
        self.assertEqual(tasks, ["Task 7", "Task 6", "Task 5", "Task 4", "Task 3"])

    def test_other_and_unfinished_lines(self):
        path = self.log("one.jsonl", {"type": "summary", "summary": "Text"}, prompt(0), {"type": "system", "uuid": "s"},
                        reply(1, "m1"))
        with path.open("ab") as file:
            file.write('{"type": "assistant", "text": "caf\u00e9'.encode()[:-1])
        self.log("empty.jsonl", prompt(0))
        self.assertEqual(self.rows()["main session"], ["1", "1.0", "1.0", "0.0", "2", "3", "1", "100%"])

    def test_unfinished_details(self):
        path = self.log("one/subagents/agent-a.jsonl", prompt(0), reply(1, "a", attributionAgent="ui-developer"))
        path.with_name("agent-a.meta.json").write_text('{"agentType": "ui-bu', encoding="utf-8")
        self.assertEqual(list(self.rows()), ["ui-developer"])

    def test_no_runs(self):
        self.assertIn(str(self.logs), self.report(code=1))
        self.log("one.jsonl", prompt(0), reply(1, "m1"))
        self.assertIn("2027-01-01", self.report("--since", "2027-01-01", code=1))

    def test_changed_log_format(self):
        changed = reply(1, "m1")
        del changed["timestamp"]
        self.log("one.jsonl", prompt(0), changed)
        self.assertIn("format has changed: 'timestamp'", self.report(code=1))

    def test_renamed_token_fields(self):
        self.log("old.jsonl", prompt(0), reply(1, "m1"))
        for field in ("input_tokens", "cache_creation_input_tokens", "cache_read_input_tokens", "output_tokens"):
            with self.subTest(field=field):
                changed = reply(1, "m2")
                changed["message"]["usage"]["renamed"] = changed["message"]["usage"].pop(field)
                self.log("new.jsonl", prompt(0), changed)
                self.assertIn(f"format has changed: '{field}'", self.report(code=1))
        self.log("new.jsonl", prompt(0), entry("assistant", 1, "Hi", message={"id": "m2"}))
        self.assertIn("format has changed: 'usage'", self.report(code=1))

    def test_task_names_print_on_any_console(self):
        self.log("one/subagents/agent-a.jsonl", prompt(0), reply(1, "a"),
                 meta={"agentType": "Explore", "description": "Old \u2192 new\nname"})
        script = f"import agent_usage, pathlib; agent_usage.ROOT = pathlib.Path({str(agent_usage.ROOT)!r}); " \
                 "raise SystemExit(agent_usage.main([]))"
        run = subprocess.run([sys.executable, "-B", "-c", script], cwd=Path(__file__).parent, capture_output=True,
                             env={**os.environ, "PYTHONIOENCODING": "ascii"})
        self.assertEqual(run.returncode, 0, run.stderr.decode())
        self.assertIn(b"Old ? new name", run.stdout)


if __name__ == "__main__":
    unittest.main()
