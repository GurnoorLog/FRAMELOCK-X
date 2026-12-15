#!/usr/bin/env python3
"""End-to-end tests for the framelock CLI."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


SCRIPT_DIR = Path(__file__).resolve().parent
CLI_DIR = SCRIPT_DIR.parent
REPO_ROOT = CLI_DIR.parent


class Result:
    def __init__(self, proc: subprocess.CompletedProcess[bytes]) -> None:
        self.returncode = proc.returncode
        self.stdout = proc.stdout.decode("utf-8", errors="replace")
        self.stderr = proc.stderr.decode("utf-8", errors="replace")
        self.raw_stdout = proc.stdout


class CliTestCase(unittest.TestCase):
    cli: Path
    tmp: Path

    @classmethod
    def setUpClass(cls) -> None:
        cls.fixture = REPO_ROOT / "tests" / "fixtures" / "recovery.flx"
        cls.demo = REPO_ROOT / "dashboard" / "demo.jsonl"
        cls.witness = REPO_ROOT / "evidence" / "witness-v1" / "native-replay.jsonl"
        cls.witness_v3 = REPO_ROOT / "evidence" / "witness-v3" / "native-recovery.jsonl"
        cls.portable = REPO_ROOT / "evidence" / "prompt1-replay.jsonl"
        cls.qnx_log = REPO_ROOT / "evidence" / "prompt2-e2e.jsonl"
        cls.config = REPO_ROOT / "core" / "verifier.defaults.toml"

    def run_cli(
        self,
        *args: str,
        input_cwd: Path | None = None,
        env: dict[str, str] | None = None,
        expect: int | None = None,
    ) -> Result:
        merged_env = os.environ.copy()
        merged_env.pop("NO_COLOR", None)
        if env:
            merged_env.update(env)
        proc = subprocess.run(
            [str(self.cli), *args],
            cwd=str(input_cwd or CLI_DIR),
            env=merged_env,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            timeout=30,
            check=False,
        )
        result = Result(proc)
        if expect is not None:
            self.assertEqual(
                result.returncode,
                expect,
                msg=(
                    f"command {args!r} returned {result.returncode}, expected {expect}\n"
                    f"stdout: {result.stdout}\nstderr: {result.stderr}"
                ),
            )
        return result

    def load_json(self, result: Result) -> dict:
        self.assertEqual(result.stderr, "", f"unexpected stderr: {result.stderr}")
        self.assertNotIn("\x1b", result.stdout, "JSON output contains ANSI escapes")
        try:
            return json.loads(result.stdout)
        except json.JSONDecodeError as exc:
            self.fail(f"invalid JSON output: {exc}\n{result.stdout[:2000]}")

    def write_temp(self, name: str, content: str) -> Path:
        path = self.tmp / name
        path.write_text(content, encoding="utf-8", newline="\n")
        return path


class CommandBasics(CliTestCase):
    def test_help_and_version(self) -> None:
        for args in (("--help",), ("help",)):
            result = self.run_cli(*args, expect=0)
            self.assertIn("Usage: framelock COMMAND", result.stdout)
            for command in ("status", "inspect", "replay", "verify", "report"):
                self.assertIn(command, result.stdout)
            self.assertEqual(result.stderr, "")
        result = self.run_cli("--version", expect=0)
        self.assertRegex(result.stdout.strip(), r"^framelock \d+\.\d+\.\d+$")
        self.assertEqual(result.stderr, "")
        result = self.run_cli(expect=2)
        self.assertIn("Usage: framelock COMMAND", result.stderr)

    def test_invalid_arguments(self) -> None:
        cases = [
            (("bogus",), "unknown command"),
            (("--bogus",), "unknown option"),
            (("replay",), "requires --file"),
            (("inspect", "--file", str(self.demo)), "requires --event"),
            (("inspect", "--event", "6"), "requires --file"),
            (("inspect", "--file", str(self.demo), "--event", "abc"), "invalid event index"),
            (("inspect", "--file", str(self.demo), "--event", "-1"), "invalid event index"),
            (("inspect", "--file", str(self.demo), "--event", "24"), "out of range"),
            (("inspect", "--file", str(self.demo), "--event", "6", "--snapshot"), "cannot be combined"),
            (("status", "--file", str(self.demo)), "--file is not valid"),
            (("status", "--event", "1"), "--event is not valid"),
            (("replay", "--file", str(self.demo), "--file", str(self.demo)), "more than once"),
            (("replay", "--file", str(self.demo), "--config", str(self.config)), "--config is not valid"),
            (("replay", "--file", str(self.demo), "--event"), "--event requires"),
            (("replay", "--file", str(self.demo), "extra"), "unexpected argument"),
            (("verify", "--file", str(self.fixture), "--snapshot"), "--snapshot is not valid"),
        ]
        for args, needle in cases:
            with self.subTest(args=args):
                result = self.run_cli(*args, expect=2)
                self.assertIn("invalid arguments", result.stderr)
                self.assertIn(needle, result.stderr)
                self.assertEqual(result.stdout, "")
        result = self.run_cli("inspect", "--file", str(self.demo), "--event", "24", expect=2)
        self.assertIn("24 events, 0..23", result.stderr)

    def test_missing_files(self) -> None:
        missing = str(self.tmp / "does-not-exist.jsonl")
        for args in (
            ("replay", "--file", missing),
            ("inspect", "--file", missing, "--event", "0"),
            ("verify", "--file", missing),
            ("verify", "--file", str(self.fixture), "--config", str(self.tmp / "nope.toml")),
            ("report", "--file", missing),
        ):
            with self.subTest(args=args):
                result = self.run_cli(*args, expect=3)
                self.assertIn("missing file", result.stderr)
                self.assertEqual(result.stdout, "")


class RecordingInspection(CliTestCase):
    def test_replay_demo_summary(self) -> None:
        result = self.run_cli("replay", "--file", str(self.demo), expect=0)
        self.assertIn("workbench_frame (schema 1)  events: 24", result.stdout)
        self.assertIn("offline inspection", result.stdout)
        self.assertNotIn("\x1b", result.stdout)
        raw = [json.loads(line) for line in self.demo.read_text(encoding="utf-8").splitlines() if line.strip()]
        fault = raw[6]
        line = next(line for line in result.stdout.splitlines() if line.strip().startswith("6  "))
        self.assertIn("fault", line)
        self.assertIn("HOLD_AMBIGUOUS/RECOVERY_REQUIRED", line)
        self.assertIn(f"{fault['decision']['ab_m'] * 1000:.6f}", line)
        self.assertIn(f"{fault['decision']['ab_limit_m'] * 1000:.6f}", line)
        self.assertIn("not committed", line)
        healthy = next(line for line in result.stdout.splitlines() if line.strip().startswith("0  "))
        self.assertIn("healthy", healthy)
        self.assertIn("VERIFIED/CONSUMED", healthy)
        self.assertIn("committed", healthy)

    def test_inspect_optical_fault_values_match_source(self) -> None:
        raw = [json.loads(line) for line in self.demo.read_text(encoding="utf-8").splitlines() if line.strip()]
        fault = raw[6]
        result = self.run_cli("inspect", "--file", str(self.demo), "--event", "6", expect=0)
        out = result.stdout
        self.assertNotIn("\x1b", out)
        decision = fault["decision"]
        motion = fault["motion"]
        self.assertIn(f"action                   {fault['action']}", out)
        self.assertIn(f"time_ns                  {fault['time_ns']}", out)
        self.assertIn(f"state / reason           {decision['state']} / {decision['reason']}", out)
        self.assertIn(f"{decision['ab_m']:.9f} m ({decision['ab_m'] * 1000:.6f} mm)", out)
        self.assertIn(f"{decision['ab_limit_m']:.9f} m ({decision['ab_limit_m'] * 1000:.6f} mm)", out)
        self.assertIn("EXCEEDS", out)
        self.assertIn(f"applied                  no ({motion['applied']})", out)
        self.assertIn("NOT COMMITTED", out)
        for obs in fault["observations"]:
            self.assertIn(f"capture_ns {obs['capture_ns']}", out)
            self.assertIn(f"x {obs['pose'][0]:.12f} m", out)
        self.assertIn(f"command id               {fault['result']['command']}", out)
        self.assertIn(f"epoch                    {decision['epoch']}", out)

    def test_inspect_healthy_motion(self) -> None:
        raw = [json.loads(line) for line in self.demo.read_text(encoding="utf-8").splitlines() if line.strip()]
        healthy = raw[0]
        self.assertEqual(healthy["result"]["state"], "VERIFIED")
        self.assertEqual(healthy["motion"]["applied"], 1)
        result = self.run_cli("replay", "--file", str(self.demo), "--event", "0", expect=0)
        out = result.stdout
        self.assertIn("VERIFIED / CONSUMED", out)
        self.assertIn("VERIFIED / AGREEMENT", out)
        self.assertIn(f"applied                  yes ({healthy['motion']['applied']})", out)
        self.assertIn("COMMITTED -", out)

    def test_unknown_transaction_outcome(self) -> None:
        raw = [
            json.loads(line)
            for line in self.witness.read_text(encoding="utf-8").splitlines()
            if line.strip()
        ]
        event = raw[31]
        self.assertEqual(event["result"]["outcome"], 2)
        self.assertEqual(event["result"]["error"], 3)
        result = self.run_cli("inspect", "--file", str(self.witness), "--event", "31", expect=0)
        out = result.stdout
        self.assertIn("HOLD_STALE / STALE", out)
        self.assertIn(f"error                    {event['result']['error']}", out)
        self.assertIn(f"transaction outcome      UNKNOWN ({event['result']['outcome']})", out)
        self.assertIn("UNKNOWN - no confirmed commit", out)
        self.assertNotIn("COMMITTED -", out)

    def test_explicit_recovery_evidence(self) -> None:
        raw = [json.loads(line) for line in self.demo.read_text(encoding="utf-8").splitlines() if line.strip()]
        begin = self.run_cli("inspect", "--file", str(self.demo), "--event", "8", expect=0)
        self.assertIn("action                   begin", begin.stdout)
        self.assertIn("REVALIDATING / RECOVERY_PENDING", begin.stdout)
        self.assertIn("no motion transaction recorded", begin.stdout.lower())
        finish = self.run_cli("inspect", "--file", str(self.demo), "--event", "11", expect=0)
        self.assertIn("action                   finish", finish.stdout)
        self.assertIn("VERIFIED / RECOVERED", finish.stdout)
        self.assertIn("recovery", raw[11]["decision"])
        summary = self.run_cli("replay", "--file", str(self.demo), expect=0)
        self.assertEqual(summary.stdout.count("begin"), len([e for e in raw if e["action"] == "begin"]))
        self.assertEqual(summary.stdout.count("finish"), len([e for e in raw if e["action"] == "finish"]))
        self.assertIn("RECOVERED", summary.stdout)

    def test_witness_mixed_schema_recording(self) -> None:
        raw = [
            json.loads(line)
            for line in self.witness.read_text(encoding="utf-8").splitlines()
            if line.strip()
        ]
        self.assertIn(1, {e["schema"] for e in raw})
        self.assertIn(2, {e["schema"] for e in raw})
        result = self.run_cli("replay", "--file", str(self.witness), expect=0)
        self.assertIn("workbench_frame (schemas 1 and 2 mixed)  events: 37", result.stdout)
        self.assertIn("WITNESS_DISAGREEMENT", result.stdout)
        witness_detail = self.run_cli("inspect", "--file", str(self.witness), "--event", "1", expect=0)
        self.assertIn("WITNESS_DISAGREEMENT", witness_detail.stdout)
        self.assertIn("range                    landmark 0", witness_detail.stdout)
        self.assertEqual(witness_detail.stdout.count("landmark "), 3)

    def test_wrapped_recording_and_harness_summary(self) -> None:
        raw = [
            json.loads(line)
            for line in self.witness_v3.read_text(encoding="utf-8").splitlines()
            if line.strip()
        ]
        frame_records = [entry for entry in raw if "frame" in entry]
        summaries = [entry for entry in raw if "frame" not in entry]
        self.assertEqual(len(summaries), 1)
        result = self.run_cli("replay", "--file", str(self.witness_v3), expect=0)
        self.assertIn(f"events: {len(frame_records)}", result.stdout)
        self.assertIn("1 harness summary line skipped", result.stdout)
        detail = self.run_cli("inspect", "--file", str(self.witness_v3), "--event", "0", expect=0)
        self.assertIn(f"case                     {frame_records[0]['case']}", detail.stdout)
        self.assertIn("VERIFIED / CONSUMED", detail.stdout)

    def test_portable_replay_recording(self) -> None:
        result = self.run_cli("replay", "--file", str(self.portable), expect=0)
        self.assertIn("format                   replay_event  events: 11", result.stdout)
        self.assertIn("OUTLIER_HYPOTHESIS", result.stdout)
        self.assertIn("not QNX motion authority", result.stdout)
        detail = self.run_cli("inspect", "--file", str(self.portable), "--event", "3", expect=0)
        self.assertIn("HOLD_FAULT / OUTLIER_HYPOTHESIS", detail.stdout)
        self.assertIn("0.200000000 m (200.000000 mm)", detail.stdout)
        self.assertIn("DISAGREE", detail.stdout)

    def test_raw_qnx_event_log(self) -> None:
        lines = [line for line in self.qnx_log.read_text(encoding="utf-8").splitlines() if line.strip()]
        result = self.run_cli("replay", "--file", str(self.qnx_log), expect=0)
        self.assertIn(f"qnx_event  events: {len(lines)}", result.stdout)
        detail = self.run_cli("inspect", "--file", str(self.qnx_log), "--event", "0", expect=0)
        first = json.loads(lines[0])
        self.assertIn(f"action                   {first['action']}", detail.stdout)
        self.assertIn(f"state                    {first['state']}", detail.stdout)
        self.assertIn(f"reason                   {first['reason']}", detail.stdout)
        self.assertIn(f"pid                      {first['pid']}", detail.stdout)
        report = self.run_cli("report", "--file", str(self.qnx_log), expect=0)
        parsed = self.load_json(report)
        self.assertEqual(len(parsed["events"]), len(lines))
        self.assertEqual(parsed["events"][0]["event"], json.loads(lines[0])["event"])


class JsonOutput(CliTestCase):
    def test_replay_and_inspect_json_match_source(self) -> None:
        raw = [json.loads(line) for line in self.demo.read_text(encoding="utf-8").splitlines() if line.strip()]
        replay = self.load_json(self.run_cli("replay", "--file", str(self.demo), "--json", expect=0))
        self.assertEqual(replay["schema"], "framelock-cli-replay/1")
        self.assertEqual(replay["command"], "replay")
        self.assertTrue(replay["offline_only"])
        self.assertEqual(replay["source"]["event_count"], len(raw))
        self.assertEqual(replay["source"]["schema_version"], 1)
        self.assertEqual(len(replay["events"]), len(raw))
        for index, source in enumerate(raw):
            event = replay["events"][index]
            self.assertEqual(event["index"], index)
            self.assertEqual(event["action"], source["action"])
            self.assertEqual(event["time_ns"], source["time_ns"])
            for key in (
                "result",
                "decision",
                "motion",
                "observations",
                "registration",
                "planned",
                "derived_limits",
                "events",
            ):
                self.assertEqual(event[key], source[key], msg=f"event {index} key {key}")
        inspect = self.load_json(
            self.run_cli("inspect", "--file", str(self.demo), "--event", "6", "--json", expect=0)
        )
        self.assertEqual(inspect["schema"], "framelock-cli-event/1")
        self.assertEqual(inspect["index"], 6)
        self.assertEqual(inspect["event"]["index"], 6)
        self.assertEqual(inspect["event"]["decision"], raw[6]["decision"])
        self.assertEqual(inspect["event"]["motion"], raw[6]["motion"])
        self.assertEqual(inspect["event"]["observations"], raw[6]["observations"])
        replay_event = self.load_json(
            self.run_cli("replay", "--file", str(self.demo), "--event", "6", "--json", expect=0)
        )
        self.assertEqual(replay_event["schema"], "framelock-cli-event/1")
        self.assertEqual(replay_event["command"], "replay")
        self.assertEqual(replay_event["event"], inspect["event"])
        default_colors = self.run_cli("replay", "--file", str(self.demo), "--no-color", expect=0)
        self.assertNotIn("\x1b", default_colors.stdout)

    def test_wrapped_null_time_and_skipped_summary_json(self) -> None:
        lines = [
            json.loads(line)
            for line in self.witness_v3.read_text(encoding="utf-8").splitlines()
            if line.strip()
        ]
        frames = [entry for entry in lines if "frame" in entry]
        null_index = next(
            i for i, entry in enumerate(frames) if entry["frame"].get("time_ns") is None
        )
        result = self.load_json(
            self.run_cli("inspect", "--file", str(self.witness_v3), "--event", str(null_index), "--json", expect=0)
        )
        self.assertIsNone(result["event"]["time_ns"])
        self.assertEqual(result["skipped_source_lines"], 1)
        report = self.load_json(self.run_cli("report", "--file", str(self.witness_v3), expect=0))
        self.assertEqual(report["schema"], "framelock-cli-report/1")
        self.assertEqual(report["source"]["event_count"], len(frames))
        self.assertEqual(report["source"]["skipped_source_lines"], 1)
        self.assertEqual(report["source"]["schema_versions"], [1, 2])
        time_index = next(i for i, entry in enumerate(frames) if entry["frame"].get("time_ns") is None)
        self.assertIsNone(report["events"][time_index]["time_ns"])

    def test_witness_report_fidelity_and_unknown_outcome(self) -> None:
        raw = [
            json.loads(line)
            for line in self.witness.read_text(encoding="utf-8").splitlines()
            if line.strip()
        ]
        report = self.load_json(self.run_cli("report", "--file", str(self.witness), expect=0))
        self.assertEqual(report["schema"], "framelock-cli-report/1")
        self.assertEqual(report["command"], "report")
        self.assertTrue(report["offline_only"])
        self.assertEqual(len(report["events"]), len(raw))
        for index, source in enumerate(raw):
            event = report["events"][index]
            self.assertEqual(event["result"], source["result"])
            self.assertEqual(event["decision"], source["decision"])
            self.assertEqual(event["motion"], source["motion"])
            self.assertEqual(event["observations"], source["observations"])
            self.assertEqual(event["events"], source["events"])
        self.assertEqual(report["events"][31]["result"]["outcome"], 2)
        self.assertEqual(report["events"][31]["result"]["error"], 3)

    def test_demo_report_summary_counts(self) -> None:
        raw = [json.loads(line) for line in self.demo.read_text(encoding="utf-8").splitlines() if line.strip()]
        report = self.load_json(self.run_cli("report", "--file", str(self.demo), expect=0))
        self.assertEqual(report["schema"], "framelock-cli-report/1")
        self.assertEqual(report["source"]["event_count"], 24)
        self.assertEqual(report["summary"]["event_count"], 24)
        expected_actions: dict[str, int] = {}
        expected_results: dict[str, int] = {}
        for event in raw:
            expected_actions[event["action"]] = expected_actions.get(event["action"], 0) + 1
            state = event["result"]["state"]
            expected_results[state] = expected_results.get(state, 0) + 1
        self.assertEqual(report["summary"]["actions"], expected_actions)
        self.assertEqual(report["summary"]["result_states"], expected_results)
        fault = report["events"][6]
        self.assertEqual(fault["decision"]["ab_m"], raw[6]["decision"]["ab_m"])
        self.assertEqual(fault["decision"]["ab_limit_m"], raw[6]["decision"]["ab_limit_m"])
        self.assertEqual(fault["motion"]["applied"], 0)

    def test_verify_json_is_offline_only(self) -> None:
        report = self.load_json(
            self.run_cli("verify", "--file", str(self.fixture), "--json", expect=0)
        )
        self.assertEqual(report["schema"], "framelock-cli-verify/1")
        self.assertEqual(report["command"], "verify")
        self.assertEqual(report["mode"], "offline-portable-verifier")
        self.assertTrue(report["offline_only"])
        self.assertFalse(report["qnx_authority_contacted"])
        self.assertFalse(report["motion_authorized"])
        self.assertEqual(report["summary"]["event_count"], 11)
        expected_reasons = [
            "AGREEMENT",
            "GRANTED",
            "CONSUMED",
            "AMBIGUOUS",
            "RECOVERY_PENDING",
            "RECOVERY_PENDING",
            "RECOVERY_PENDING",
            "RECOVERY_PENDING",
            "RECOVERED",
            "GRANTED",
            "AMBIGUOUS",
        ]
        self.assertEqual([e["reason"] for e in report["events"]], expected_reasons)
        expected_verdicts = ["HOLD", "ALLOW", "ALLOW"] + ["HOLD"] * 6 + ["ALLOW", "HOLD"]
        expected_allow = [verdict == "ALLOW" for verdict in expected_verdicts]
        self.assertEqual([e["verifier_verdict"] for e in report["events"]], expected_verdicts)
        self.assertEqual([e["verifier_allow"] for e in report["events"]], expected_allow)
        fault = report["events"][3]
        self.assertIsNone(fault["hypothesis"])
        self.assertAlmostEqual(fault["pairs"][0]["distance_m"], 0.2, places=9)
        self.assertAlmostEqual(fault["pairs"][0]["tolerance_m"], 0.039, places=9)
        self.assertEqual(fault["sources"][1]["age_ns"], 10000000)

    def test_verify_text_and_report_scenario(self) -> None:
        text = self.run_cli("verify", "--file", str(self.fixture), expect=0)
        self.assertIn("offline evaluation only; no QNX service contacted; no motion authorized", text.stdout)
        self.assertIn("never grants QNX motion authority", text.stdout)
        self.assertNotIn("\x1b", text.stdout)
        report = self.load_json(self.run_cli("report", "--file", str(self.fixture), expect=0))
        self.assertEqual(report["schema"], "framelock-cli-report/1")
        self.assertEqual(report["command"], "report")
        self.assertEqual(report["mode"], "offline-portable-verifier")
        self.assertTrue(report["offline_only"])
        self.assertFalse(report["qnx_authority_contacted"])
        self.assertFalse(report["motion_authorized"])
        self.assertEqual(report["summary"]["event_count"], 11)
        self.assertEqual(len(report["events"]), 11)
        self.assertEqual(report["events"][8]["reason"], "RECOVERED")
        # Explicit config path produces the same verification decisions.
        with_config = self.load_json(
            self.run_cli(
                "verify", "--file", str(self.fixture), "--config", str(self.config), "--json", expect=0
            )
        )
        self.assertEqual(with_config["events"], report["events"])

    def test_report_json_flag_and_config_validation(self) -> None:
        first = self.run_cli("report", "--file", str(self.demo), expect=0)
        second = self.run_cli("report", "--file", str(self.demo), "--json", expect=0)
        self.assertEqual(first.stdout, second.stdout)
        self.load_json(first)
        result = self.run_cli("report", "--file", str(self.demo), "--config", str(self.config), expect=2)
        self.assertIn("--config applies only to .flx", result.stderr)

    def test_status_and_snapshot_unavailable_json(self) -> None:
        status = self.run_cli("status", "--json")
        if sys.platform == "win32":
            self.assertEqual(status.returncode, 4)
        else:
            self.assertIn(status.returncode, (0, 4))
        parsed = self.load_json(status)
        self.assertEqual(parsed["schema"], "framelock-cli-status/1")
        self.assertEqual(parsed["authority"], "safety")
        self.assertTrue(parsed["read_only"])
        self.assertIsInstance(parsed["available"], bool)
        self.assertIn("pose", parsed)
        if not parsed["available"]:
            self.assertFalse(parsed["connected"])
            self.assertIsNone(parsed["state"])
            self.assertIsNone(parsed["pose"])
            self.assertIsNotNone(parsed["connection_error"])
        snapshot = self.run_cli("inspect", "--snapshot", "--json")
        if sys.platform == "win32":
            self.assertEqual(snapshot.returncode, 4)
        else:
            self.assertIn(snapshot.returncode, (0, 4))
        snap = self.load_json(snapshot)
        self.assertEqual(snap["schema"], "framelock-cli-snapshot/1")
        self.assertEqual(snap["mode"], "snapshot")
        self.assertEqual(snap["authority"], "motion")
        self.assertTrue(snap["read_only"])
        if not snap["available"]:
            self.assertFalse(snap["connected"])
            self.assertIsNone(snap["pose"])
        text_status = self.run_cli("status")
        self.assertNotIn("\x1b", text_status.stdout)
        self.assertIn("UNAVAILABLE", text_status.stdout)
        text_snap = self.run_cli("inspect", "--snapshot")
        self.assertNotIn("\x1b", text_snap.stdout)
        self.assertIn("UNAVAILABLE", text_snap.stdout)


class MalformedInput(CliTestCase):
    def test_malformed_recordings_are_transactional(self) -> None:
        first = self.demo.read_text(encoding="utf-8").splitlines()[0]
        base = json.loads(first)
        missing_state = json.loads(first)
        del missing_state["result"]["state"]
        bad_schema = json.loads(first)
        bad_schema["schema"] = 3
        portable_line = self.portable.read_text(encoding="utf-8").splitlines()[0]
        files = {
            "truncated.jsonl": first[: len(first) // 2],
            "scalar.jsonl": "[1, 2]\n",
            "empty.jsonl": "",
            "missing_state.jsonl": json.dumps(missing_state) + "\n",
            "nul_key.jsonl": first.replace('"action"', '"action\\u0000suffix"', 1) + "\n",
            "bad_schema.jsonl": json.dumps(bad_schema) + "\n",
            "mixed.jsonl": first + "\n" + portable_line + "\n",
            "missing_key.jsonl": json.dumps({**base, "decision": {"state": "VERIFIED", "ab_m": "oops"}}) + "\n",
        }
        for name, content in files.items():
            path = self.write_temp(name, content)
            for command in (
                ("replay", "--file", str(path)),
                ("inspect", "--file", str(path), "--event", "0"),
                ("report", "--file", str(path)),
            ):
                with self.subTest(file=name, command=command[0]):
                    result = self.run_cli(*command, expect=5)
                    self.assertEqual(result.stdout, "")
                    self.assertIn("invalid evidence", result.stderr)

    def test_verify_rejects_json_and_malformed_scenarios(self) -> None:
        result = self.run_cli("verify", "--file", str(self.demo), expect=5)
        self.assertIn("invalid evidence", result.stderr)
        self.assertIn(".flx", result.stderr)
        self.assertEqual(result.stdout, "")
        fixture = self.fixture.read_text(encoding="utf-8")
        malformed = self.write_temp("malformed.flx", fixture + "\nevaluate 18446744073709551616\n")
        for command in ("verify", "report"):
            with self.subTest(command=command):
                result = self.run_cli(command, "--file", str(malformed), expect=5)
                self.assertEqual(result.stdout, "")
                self.assertIn("invalid evidence", result.stderr)
        config = self.config.read_text(encoding="utf-8")
        duplicate = self.write_temp("duplicate.toml", config + "\ncapture_ttl_ms = 100\n")
        for command in ("verify", "report"):
            with self.subTest(command=command, config="duplicate"):
                result = self.run_cli(
                    command, "--file", str(self.fixture), "--config", str(duplicate), expect=5
                )
                self.assertEqual(result.stdout, "")
                self.assertIn("invalid evidence", result.stderr)
        garbage = self.write_temp("not-a-scenario.txt", "this is not a scenario\n")
        result = self.run_cli("verify", "--file", str(garbage), expect=5)
        self.assertIn("invalid evidence", result.stderr)
        self.assertEqual(result.stdout, "")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", required=True, help="path to the framelock executable")
    args = parser.parse_args()
    cli_path = Path(args.cli).resolve()
    if not cli_path.is_file():
        print(f"framelock executable not found: {cli_path}", file=sys.stderr)
        return 2
    CliTestCase.cli = cli_path
    temp_root = cli_path.parent
    CliTestCase.tmp = Path(tempfile.mkdtemp(prefix="framelock-tests-", dir=str(temp_root)))
    loader = unittest.TestLoader()
    suite = unittest.TestSuite()
    for case in (
        CommandBasics,
        RecordingInspection,
        JsonOutput,
        MalformedInput,
    ):
        suite.addTests(loader.loadTestsFromTestCase(case))
    runner = unittest.TextTestRunner(verbosity=2)
    try:
        result = runner.run(suite)
    finally:
        shutil.rmtree(CliTestCase.tmp, ignore_errors=True)
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
