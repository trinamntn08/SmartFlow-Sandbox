"""Exercise the agent report CLI with synthetic Codex rollouts."""

from datetime import datetime, timedelta, timezone
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
START = datetime(2026, 12, 10, 12, tzinfo=timezone.utc)


def record(minute, kind, **payload):
    timestamp = (START + timedelta(minutes=minute)).isoformat().replace("+00:00", "Z")
    return {"timestamp": timestamp, "type": kind, "payload": payload}


def meta(thread="main", minute=0, cwd=ROOT, **fields):
    entry = record(minute, "session_meta", id=thread, session_id="shared", cwd=str(cwd), **fields)
    entry["payload"]["timestamp"] = entry["timestamp"]
    return entry


def event(minute, kind, **fields):
    return record(minute, "event_msg", type=kind, **fields)


def tool(minute, kind, call, name="exec"):
    return record(minute, "response_item", type=kind, call_id=call, name=name)


def counts(n=1):
    return {"input_tokens": 5000 * n, "cached_input_tokens": 3000 * n,
            "output_tokens": 1000 * n, "reasoning_output_tokens": 800 * n, "total_tokens": 6000 * n}


def response(minute, name, thread="main", n=1):
    return record(minute, "token_usage_record", thread_id=thread, response_id=name, usage=counts(n))


def snapshot(minute, n=1):
    return event(minute, "token_count", info={"total_token_usage": counts(n), "last_token_usage": counts()})


class CodexReport(unittest.TestCase):
    def setUp(self):
        self.home = Path(self.enterContext(tempfile.TemporaryDirectory())).resolve()

    def log(self, name, *entries):
        path = self.home / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("".join(json.dumps(item) + "\n" for item in entries), encoding="utf-8")
        return path

    def report(self, *args, code=0, flag="--codex", python_args=(), thread="main"):
        command = [sys.executable, "-B", *python_args, ROOT / "tools/agent_usage.py", flag, *args]
        result = subprocess.run(command, cwd=self.home, capture_output=True, text=True, encoding="utf-8",
                                env={**os.environ, "CODEX_HOME": str(self.home), "PYTHONIOENCODING": "utf-8",
                                     "CODEX_THREAD_ID": thread, "PYTHONHASHSEED": "0"})
        self.assertEqual(result.returncode, code, result.stderr)
        return result.stdout + result.stderr

    def rows(self, *args):
        table = self.report(*args).split("\n\n")[1]
        rows = [re.split(r"\s{2,}", line.strip()) for line in table.splitlines()[1:]]
        return {name: columns for name, *columns in rows}

    def test_task_uses_latest_root_only_and_distinguishes_agents(self):
        first = event(0, "task_started", turn_id="first")
        active = event(4, "task_started", turn_id="current", root_turn_id="current")
        old = response(1, "old", n=8)
        main = [meta(), first, old, event(1, "task_complete"), active, response(7, "r"),
                response(7, "r"), snapshot(7, 9)]
        self.log("sessions/main.jsonl", *main)
        self.log("archived_sessions/duplicate.jsonl", *main[:4])
        self.log("sessions/concurrent.jsonl", meta("other"), active, response(8, "q", "other"))
        for i in (1, 2):
            name = f"private-{i}"
            child = meta(name, 5, agent_role="worker", parent_thread_id="main", agent_path="/root/private")
            child["payload"]["session_id"] = "main"
            self.log(f"sessions/{name}.jsonl", child,
                     event(5, "task_started", turn_id="current", root_turn_id="current"),
                     response(5, "copied"), event(6, "task_started", turn_id="child", root_turn_id="current"),
                     response(6.5, "a", name, i), event(7, "task_complete"),
                     event(8, "task_started", turn_id="followup", root_turn_id="current"),
                     response(9, "b", name), event(9, "task_complete"))
        report = self.report("--task")
        self.assertRegex(report, r"main session\s+180.0\s+2000\s+3000\s+1000")
        self.assertRegex(report, r"worker #\d\s+120.0\s+4000\s+6000\s+2000")
        self.assertRegex(report, r"worker #\d\s+120.0\s+6000\s+9000\s+3000")
        self.assertNotIn("private", report)
        self.assertNotIn("Longest tasks", report)
        self.assertEqual(self.report("--task", "--session", "main", thread="other"), report)

    def test_task_requires_current_usage_and_identity(self):
        self.log("sessions/main.jsonl", meta(), event(0, "task_started", turn_id="old"),
                 response(1, "r"), event(2, "task_complete"), event(3, "task_started", turn_id="next"),
                 snapshot(4, 17))
        self.assertIn("unavailable", self.report("--task", code=1))
        self.assertIn("CODEX_THREAD_ID", self.report("--task", code=1, thread=""))
        self.assertNotIn("private", self.report("--task", code=1, thread="private"))
        self.assertIn("--since", self.report("--task", "--since", "2026-01-01", code=2))
        self.assertIn("--task", self.report("--session", "main", code=2))

    def test_task_turn_fallback_and_invalid_metadata(self):
        self.log("sessions/main.jsonl", meta(), event(0, "task_started", turn_id="current"),
                 response(.5, "r"))
        self.assertRegex(self.report("--task"), r"main session\s+30.0\s+2000\s+3000\s+1000")
        broken = event(2, "task_started", turn_id="next")
        broken["timestamp"] = "private"
        self.log("sessions/main.jsonl", meta(), broken)
        self.assertNotIn("private", self.report("--task", code=1))

    def test_task_matches_nested_spawn_metadata_and_excludes_prior_child_turns(self):
        self.log("sessions/main.jsonl", meta(), event(2, "task_started", turn_id="current"), response(3, "r"))
        spawn = {"agent_role": "worker", "parent_thread_id": "main"}
        child = meta("child", source={"subagent": {"thread_spawn": spawn}})
        token = response(4, "recent", "child")
        token["payload"].update(turn_id="followup", root_turn_id="current")
        self.log("sessions/child.jsonl", child,
                 event(0, "task_started", turn_id="old", root_turn_id="previous"),
                 response(1, "old", "child", n=3), event(2, "task_complete"),
                 event(3, "task_started", turn_id="followup"), token)
        self.assertRegex(self.report("--task"), r"worker\s+60\.0\s+2000\s+3000\s+1000")

    def test_task_partial_copy_preserves_explicit_root(self):
        self.log("sessions/main.jsonl", meta(), event(0, "task_started", turn_id="current"), response(1, "r"))
        start = [meta("child", agent_role="worker", parent_thread_id="main"),
                 event(1, "task_started", turn_id="work")]
        token = response(2, "recent", "child")
        token["payload"].update(turn_id="work", root_turn_id="current")
        full = [*start, token]
        for first, last in ((full, start), (start, full)):
            with self.subTest(full_first=first is full):
                self.log("sessions/child.jsonl", *first)
                self.log("archived_sessions/child.jsonl", *last)
                self.assertRegex(self.report("--task"), r"worker\s+60\.0\s+2000\s+3000\s+1000")

    def test_task_duplicate_response_preserves_known_owner(self):
        explicit = response(3, "r")
        explicit["payload"]["turn_id"] = "current"
        for token in (explicit, response(3, "r")):
            full = [meta(), event(1, "task_started", turn_id="current"), response(2, "other"), token]
            for prefix in ([], [event(0, "task_started", turn_id="old")]):
                partial = [meta(), *prefix, response(3, "r")]
                for first, last in ((full, partial), (partial, full)):
                    with self.subTest(full_first=first is full, stale_turn=bool(prefix), explicit=token is explicit):
                        self.log("sessions/main.jsonl", *first)
                        self.log("archived_sessions/main.jsonl", *last)
                        self.assertRegex(self.report("--task"), r"main session\s+120\.0\s+4000\s+6000\s+2000")

    def test_task_duplicate_resolves_root_and_time_after_owner(self):
        for thread in ("main", "worker"):
            header = meta() if thread == "main" else meta("worker", agent_role="worker", parent_thread_id="main")
            turn = "current" if thread == "main" else "child"
            old = event(0, "task_started", turn_id="old")
            full = [header, old, response(1, "old", thread, 8), event(1, "task_complete"),
                    event(2, "task_started", turn_id=turn), response(3, "r", thread)]
            duplicate = response(3, "r", thread)
            duplicate["payload"]["root_turn_id"] = "current"
            partial = [header, old, duplicate]
            for first, last in ((full, partial), (partial, full)):
                with self.subTest(thread=thread, full_first=first is full):
                    if thread == "worker":
                        self.log("sessions/main.jsonl", meta(), event(2, "task_started", turn_id="current"),
                                 response(3, "root"))
                    self.log("sessions/run.jsonl", *first)
                    self.log("archived_sessions/run.jsonl", *last)
                    name = "main session" if thread == "main" else "worker"
                    self.assertRegex(self.report("--task"), name + r"\s+60\.0\s+2000\s+3000\s+1000")
                    self.assertEqual(self.rows()[name][:2], ["1", "2.0"])

    def test_task_invalid_counts(self):
        token = response(1, "r")
        token["payload"]["usage"]["output_tokens"] = True
        self.log("sessions/main.jsonl", meta(), event(0, "task_started", turn_id="current"), token)
        self.assertIn("unavailable", self.report("--task", code=1))

    def test_parallel_calls_and_repeated_usage(self):
        self.log("sessions/2026/12/10/main.jsonl", meta(), event(0, "task_started"),
                 tool(1, "function_call", "a"), response(1, "first"), tool(2, "custom_tool_call", "b"),
                 tool(3, "function_call_output", "a"), snapshot(3), tool(5, "custom_tool_call_output", "b"),
                 response(6, "second"), response(6, "second"), snapshot(6, 2), event(6, "task_complete"))
        self.assertEqual(self.rows(), {"main session": ["1", "6.0", "2.0", "4.0", "4", "6", "2", "100%"]})
        report = self.report(flag="--gpt")
        self.assertIn("Codex", report)
        self.assertIn("estimated", report)
        self.assertIn("overlap", report)

    def test_instant_calls_preserve_log_order(self):
        pairs = [tool(1, kind, str(i)) for i in range(16) for kind in ("function_call", "function_call_output")]
        self.log("sessions/fast.jsonl", meta(), event(0, "task_started"), *pairs,
                 response(2, "first"), event(2, "task_complete"))
        self.assertEqual(self.rows()["main session"][:4], ["1", "2.0", "2.0", "0.0"])

    def test_children_keep_their_own_work_and_share_a_session(self):
        self.log("sessions/main.jsonl", meta(), event(0, "task_started"), response(1, "first"),
                 event(1, "task_complete"))
        spawn = {"agent_role": "ui-developer", "agent_path": "/root/panel", "parent_thread_id": "main"}
        self.log("sessions/child.jsonl", meta("child", source={"subagent": {"thread_spawn": spawn}},
                                             subagent_history_start_ordinal=5),
                 meta(), event(0, "task_started"), snapshot(1), event(1, "task_complete"),
                 event(2, "task_started"), response(2, "foreign"), response(5, "own", "child", n=3),
                 event(5, "task_complete", last_agent_message="private content"))
        self.assertEqual(self.rows(), {"ui-developer": ["1", "3.0", "3.0", "0.0", "6", "9", "3", "75%"],
                                       "main session": ["1", "1.0", "1.0", "0.0", "2", "3", "1", "25%"]})
        report = self.report()
        self.assertIn("panel", report)
        self.assertNotIn("private content", report)

    def test_archive_duplicate_and_cumulative_fallback(self):
        original = [meta("old", agent_role="worker", agent_nickname="Nina"), event(0, "task_started"),
                    event(0, "token_count", info=None), snapshot(1), event(1, "task_complete")]
        self.log("archived_sessions/old.jsonl", *original)
        self.log("sessions/resumed.jsonl", *original, event(200, "task_started"), snapshot(202, 3),
                 snapshot(202, 3), event(202, "turn_aborted"))
        self.assertEqual(self.rows(), {"worker": ["1", "3.0", "3.0", "0.0", "6", "9", "3", "100%"]})
        self.assertIn("Nina", self.report())

    def test_inherited_token_prefix_and_resets(self):
        prefix = [meta("child", agent_role="worker", subagent_history_start_ordinal=4),
                  event(0, "task_started"), snapshot(1, 10), event(1, "task_complete"),
                  event(2, "task_started")]
        reset = snapshot(3, 12)
        reset["payload"]["info"]["last_token_usage"] = counts(12)
        for case, own, expected in (("continuation", [snapshot(3, 11), snapshot(4, 12)], ["4", "6", "2"]),
                                    ("smaller total", [snapshot(3), snapshot(4, 12)], ["24", "36", "12"]),
                                    ("larger reset", [reset], ["24", "36", "12"])):
            with self.subTest(case=case):
                self.log("sessions/fork.jsonl", *prefix, *own, event(5, "task_complete"))
                self.assertEqual(self.rows()["worker"][4:7], expected)

    def test_repeated_parent_snapshot_is_not_child_usage(self):
        prefix = [meta("child", agent_role="worker", subagent_history_start_ordinal=4),
                  event(0, "task_started"), snapshot(1), event(1, "task_complete"),
                  event(2, "task_started"), snapshot(2), snapshot(3)]
        self.log("sessions/fork.jsonl", *prefix, snapshot(4, 2), event(5, "task_complete"))
        self.assertEqual(self.rows()["worker"][4:7], ["2", "3", "1"])
        self.log("sessions/fork.jsonl", *prefix, event(5, "turn_aborted"))
        self.assertIn("No Codex runs", self.report(code=1))

    def test_followup_with_no_response_still_counts_work(self):
        own = response(1, "first")
        own["payload"]["turn_id"] = "work"
        foreign = response(10, "foreign", "other")
        foreign["payload"]["turn_id"] = "other"
        self.log("sessions/main.jsonl", meta(), event(0, "task_started", turn_id="work"),
                 own, event(1, "task_complete"), event(5, "task_started", turn_id="aborted"),
                 tool(6, "function_call", "a"), event(8, "turn_aborted"),
                 event(9, "task_started", turn_id="other"), foreign, event(10, "task_complete"))
        self.assertEqual(self.rows()["main session"], ["1", "4.0", "2.0", "2.0", "2", "3", "1", "100%"])

    def test_turn_ids_take_priority_over_an_unreliable_history_boundary(self):
        own = response(103, "second", "child")
        own["payload"]["turn_id"] = "work"
        self.log("sessions/fork.jsonl", meta("child", minute=100, agent_path="/root/check",
                                            agent_role=None, subagent_history_start_ordinal=9),
                 event(100, "task_started", turn_id="copied"), response(101, "first"),
                 event(101, "task_complete"), event(102, "task_started", turn_id="work"),
                 own, snapshot(103, 45), event(104, "turn_aborted"))
        row, = self.rows().items()
        self.assertNotEqual(row[0], "main session")
        self.assertEqual(row[1], ["1", "2.0", "2.0", "0.0", "2", "3", "1", "100%"])
        self.assertIn("check", self.report())

    def test_compressed_session(self):
        try:
            from compression import zstd
        except ImportError:
            try:
                from backports import zstd
            except ImportError:
                self.skipTest("Zstandard support is optional before Python 3.14")
        path = self.log("sessions/older.jsonl.zst", meta(), event(0, "task_started"),
                        response(1, "first"), event(2, "task_complete"))
        path.write_bytes(zstd.compress(path.read_bytes()))
        self.assertEqual(self.rows()["main session"][:2], ["1", "2.0"])

    def test_corrupt_compressed_session(self):
        self.log("sessions/bad.jsonl.zst", meta())
        report = self.report(code=1)
        self.assertNotIn("Traceback", report)
        self.assertIn("compressed Codex", report)

    @unittest.skipIf(sys.version_info >= (3, 14), "Python includes Zstandard")
    def test_missing_zstd_warns_and_still_reports_plain_logs(self):
        self.log("sessions/plain.jsonl", meta(), snapshot(1))
        self.log("sessions/compressed.jsonl.zst")
        report = self.report(python_args=("-S",))
        self.assertIn("main session", report)
        self.assertIn("backports.zstd", report)

    def test_project_and_local_start_date_filter_before_measuring(self):
        malformed = response(1, "broken")
        del malformed["payload"]["usage"]["cached_input_tokens"]
        self.log("sessions/unrelated.jsonl", meta("other", 5000, cwd=ROOT.parent), malformed)
        self.log("sessions/old.jsonl", meta(), malformed)
        start = meta("recent", 4320)
        self.log("archived_sessions/recent.jsonl", start, event(4320, "task_started"),
                 snapshot(4321), event(4321, "task_complete"))
        day = datetime.fromisoformat(start["timestamp"]).astimezone().date().isoformat()
        self.assertEqual(self.rows("--since", day)["main session"][:2], ["1", "1.0"])
        self.assertIn("cached_input_tokens", self.report(code=1))
        self.assertIn("No Codex runs", self.report("--since", "2027-01-01", code=1))

    def test_waits_pauses_and_live_tail(self):
        path = self.log("sessions/live.jsonl", meta(), event(0, "task_started"),
                        tool(1, "function_call", "q", "request_user_input"),
                        tool(5, "function_call_output", "q"), response(6, "first"),
                        tool(7, "custom_tool_call", "c"), tool(67, "custom_tool_call_output", "c"),
                        response(68, "last"))
        with path.open("ab") as file:
            file.write(b'{"type": "response_item", "payload": "\xc3')
        self.assertEqual(self.rows()["main session"][:4], ["1", "4.0", "4.0", "0.0"])
        self.assertIn("1.0 hours", self.report())

    def test_empty(self):
        self.log("sessions/empty.jsonl", meta(), event(0, "task_started"), event(1, "token_count", info=None))
        self.assertIn("No Codex runs", self.report(code=1))

    def test_unfinished_header(self):
        self.log("sessions/valid.jsonl", meta(), snapshot(1))
        self.log("sessions/writing.jsonl").write_bytes(b'{"type": "session_meta", "payload": ')
        self.assertIn("main session", self.report())

    def test_malformed_complete_records_fail_cleanly(self):
        bad_cwd = meta()
        bad_cwd["payload"]["cwd"] = ["private content"]
        for name, entries in (("cwd", [bad_cwd]),
                              ("payload", [meta(), {"type": "event_msg", "payload": None}]),
                              ("record", [["private content"]])):
            with self.subTest(name=name):
                self.log("sessions/bad.jsonl", *entries)
                message = self.report(code=1)
                self.assertIn("Cannot read Codex logs", message)
                self.assertIn(name, message)
                self.assertNotIn("Traceback", message)
                self.assertNotIn("private content", message)

    def test_invalid_identity_metadata(self):
        for field in ("agent_role", "agent_path", "agent_nickname", "id"):
            with self.subTest(field=field):
                header = meta()
                header["payload"][field] = ["private content"]
                self.log("sessions/bad.jsonl", header, snapshot(1))
                message = self.report(code=1)
                self.assertIn("invalid " + field, message)
                self.assertNotIn("Traceback", message)
                self.assertNotIn("private content", message)
        spawn = {"agent_nickname": {"name": "private content"}}
        self.log("sessions/bad.jsonl", meta(source={"subagent": {"thread_spawn": spawn}}), snapshot(1))
        self.assertIn("invalid agent_nickname", self.report(code=1))


if __name__ == "__main__":
    unittest.main()
