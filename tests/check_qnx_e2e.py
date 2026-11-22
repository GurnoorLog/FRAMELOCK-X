"""Check native guest evidence without replaying or replacing its IPC."""

import argparse
import json
import math
import re
from pathlib import Path


def require(condition, message):
    if not condition:
        raise ValueError(message)


def pose(row):
    return tuple(row[key] for key in ("x_m", "y_m", "heading_rad"))


def close(actual, expected, label):
    require(all(math.isclose(a, b, abs_tol=2e-11, rel_tol=0)
                for a, b in zip(actual, expected)), f"{label}: {actual} != {expected}")


def advance(prior, delta):
    x, y, heading = prior
    dx, dy, turn = delta
    return (x + math.cos(heading) * dx - math.sin(heading) * dy,
            y + math.sin(heading) * dx + math.cos(heading) * dy, heading + turn)


def parse(transcript):
    runs = {}
    run = None
    for line in transcript.splitlines():
        if line.startswith("BEGIN_RUN "):
            name = line.split()[1]
            require(name not in runs, f"duplicate run {name}")
            runs[name] = {"events": [], "stages": {}, "pids": {}, "pidin": {}, "ended": False}
            run = runs[name]
            stage = "init"
        elif line.startswith("PIDS "):
            run["pids"] = {role: int(pid) for role, pid in re.findall(r"(\w+)=(\d+)", line)}
        elif line.startswith("RESTART_PID "):
            run["restart"] = int(line.rsplit("=", 1)[1])
        elif line.startswith("END_RUN "):
            require(line.split()[1] == name, "misordered run boundary")
            run["ended"] = True
            run = None
        elif run is not None and (match := re.match(r"^\s*(\d+)\s+\.\./(framelock_\w+)\s+", line)):
            run["pidin"][int(match[1])] = match[2]
        elif run is not None and line.startswith("{"):
            event = json.loads(line)
            require(event["env"] == "qnx", f"wrong evidence environment: {event}")
            run["events"].append(event)
            if event["event"] == "mark":
                stage = event["test"]
            elif event["event"] in ("cli", "probe"):
                run["stages"].setdefault(stage, []).append(event)
    return runs


def check(name, run, legacy_attribution=False):
    stages = run["stages"]
    pids = run["pids"]
    events = run["events"]
    zero = (0.0, 0.0, 0.0)
    delta = (.004, .001, .002)
    require(run["ended"] and set(pids) == {"sensor", "motion", "safety"} and
            len(set(pids.values())) == 3 and run["restart"] not in pids.values(),
            f"{name}: independent processes or cleanup missing")
    starters = {row["pid"]: row["role"] for row in events if row["event"] == "start"}
    require(starters == {**{pid: role for role, pid in pids.items()}, run["restart"]: "safety"},
            f"{name}: channel log PID mismatch")
    require(run["pidin"] == {pids["sensor"]: "framelock_sensor_sim",
            pids["motion"]: "framelock_motion_sim", pids["safety"]: "framelock_safety",
            run["restart"]: "framelock_safety"}, f"{name}: kernel process-name mismatch")
    require([row["pid"] for row in stages["init"]] == [pids["sensor"], pids["motion"], pids["safety"]],
            f"{name}: direct IPC status PID mismatch")
    require(stages["init"][-1]["state"] == "INIT", f"{name}: startup did not hold")

    def denied(row, expected, label, reason=None, state=None):
        require(not row["allow"] and (reason is None or row["reason"] == reason) and
                (state is None or row["state"] == state), f"{label}: unexpected reply {row}")
        close(pose(row), expected, label)

    def allowed(row, prior, label):
        require(row["allow"] == 1 and row["reason"] == "CONSUMED" and row["error"] == 0,
                f"{label}: expected exact grant {row}")
        close(pose(row), advance(prior, delta), label)
        return pose(row)

    short, version, length, bypass, status, snapshot = stages["T6"]
    require(all(x["passed"] for x in (short, version, length, bypass)) and
            status["state"] == "INIT" and len([x for x in events if x["event"] == "protocol_reject"]) == 3,
            f"{name}: T6 probe rejection")
    close(pose(snapshot), zero, "T6")
    healthy1, healthy2, snapshot = stages["T1"]
    p = allowed(healthy1, zero, "T1 first")
    p = allowed(healthy2, p, "T1 second")
    close(pose(snapshot), p, "T1 pose query")
    t1 = p
    for row in stages["T2"][:3]:
        denied(row, p, "T2", state="HOLD_FAULT" if legacy_attribution else "HOLD_AMBIGUOUS")
    close(pose(stages["T2"][-1]), p, "T2 pose query")
    optical = [e for e in events if e["event"] == "observations" and
               .19 < e.get("ab_m", 0) < .21 and e.get("ac_m", 1) < .01]
    reason, source = ("OUTLIER_HYPOTHESIS", 1) if legacy_attribution else ("AMBIGUOUS", 3)
    require(len(optical) == 3 and all(row["reason"] == reason and row["hypothesis"] == source and
            row["ab_m"] > row["ab_limit_m"] for row in optical), f"{name}: optical disagreement evidence")

    begin, first, early, second, finish, old, healthy, snapshot = stages["T3"]
    require(begin["epoch"] == healthy2["epoch"] + 1 and begin["state"] == "REVALIDATING" and
            early["state"] == "REVALIDATING" and early["recovery"] == 1 and not early["allow"] and
            finish["state"] == "VERIFIED" and finish["reason"] == "RECOVERED" and finish["recovery"] == 2,
            f"{name}: T3 recovery sequence")
    for row in (first, second):
        denied(row, p, "T3 pending", "RECOVERY_PENDING")
    denied(old, p, "T3 old grant", "EPOCH")
    require(old["command"] == healthy2["command"] and old["command_epoch"] == healthy2["epoch"],
            f"{name}: T3 did not replay the old exact command")
    p = allowed(healthy, p, "T3 post-recovery")
    close(pose(snapshot), p, "T3 pose query")
    t3 = p

    t4 = stages["T4"]
    for row in t4[:2]:
        denied(row, p, "T4 ambiguous", state="HOLD_AMBIGUOUS")
    for row in (t4[7], t4[8]):
        denied(row, p, "T4 missing", state="HOLD_STALE")
    for index in (2, 9):
        close(pose(t4[index]), p, "T4 pose query")
    require(any(e["event"] == "observations" and e["reason"] == "AMBIGUOUS" for e in events) and
            any(e["event"] == "observations" and e["reason"] == "MISSING" for e in events),
            f"{name}: T4 has no native observation verdict")

    duplicate, expired, stale, snapshot, *recovery = stages["T7"]
    p = advance(p, delta)  # The duplicate probe issues a fresh command before retrying it.
    denied(duplicate, p, "T7 duplicate", "COMMAND_ORDER")
    denied(expired, p, "T7 expired", "EXPIRED")
    denied(stale, p, "T7 stale verification", "STALE", "HOLD_STALE")
    close(pose(snapshot), p, "T7 pose query")
    t7 = pose(snapshot)
    p = allowed(recovery[-1], p, "T7 restored before service failure")
    t5_before = p

    paused, pause_pose, dead1, dead2, dead_pose = stages["T5"]
    for row in (paused, dead1, dead2):
        denied(row, p, "T5 failed request", state="HOLD_STALE")
    require(paused["error"] == 260 and dead1["error"] == dead2["error"] == 3,
            f"{name}: T5 expected QNX ETIMEDOUT (260) and ESRCH (3)")
    close(pose(pause_pose), p, "T5 paused pose query")
    close(pose(dead_pose), p, "T5 dead pose query")

    restart, old, startup, snapshot, *recovery = stages["T8"]
    require(restart["state"] == "INIT" and restart["pid"] == run["restart"] and
            restart["instance"] != healthy["instance"] and restart["epoch"] != duplicate["epoch"],
            f"{name}: T8 restart identity")
    denied(old, p, "T8 old command", "EPOCH")
    denied(startup, p, "T8 healthy input still needs revalidation", "STARTUP", "INIT")
    close(pose(snapshot), p, "T8 no movement before revalidation")
    p = allowed(recovery[-2], p, "T8 move after revalidation")
    close(pose(recovery[-1]), p, "T8 pose query")

    motions = [e for e in events if e["event"] == "motion"]
    grants = [e for e in events if e["event"] == "authorization" and e["allow"] == 1]
    require(len(motions) > 20 and len(grants) == sum(e["applied"] for e in motions),
            f"{name}: grant/application count mismatch")
    prior = zero
    for i, motion in enumerate(motions, start=1):
        require(motion["tick"] == i and motion["pid"] == pids["motion"] and
                motion["client_pid"] == pids["sensor"], f"{name}: native motion ordering/PID")
        if motion["applied"]:
            keys = ("instance", "command", "command_epoch", "command_session", "expiry_ns")
            matching = [g for g in grants if all(g[k] == motion[k] for k in keys)]
            require(len(matching) == 1 and matching[0]["client_pid"] == pids["motion"] and
                    matching[0]["pid"] == motion["safety_pid"] and
                    matching[0]["now_ns"] <= motion["check_ns"] < motion["expiry_ns"],
                    f"{name}: step lacks unique fresh native grant {motion}")
            close((motion["dx_m"], motion["dy_m"], motion["dtheta_rad"]), delta, "logged increment")
            close(pose(motion), advance(prior, delta), "each applied step")
        else:
            require(pose(motion) == prior, f"{name}: denied tick {i} changed the reported pose")
        prior = pose(motion)
    for e in events:
        if e["event"] in ("observations", "begin", "finish"):
            require(e["client_pid"] == pids["sensor"], f"{name}: safety did not receive from sensor")
    require(len([e for e in motions if e["mode"] == 1 and e["reason"] == "COMMAND_ORDER"]) == 1,
            f"{name}: duplicate did not exercise native verifier")

    verdicts = [(e["event"], e["state"], e["reason"], e["allow"], e["recovery"], e["hypothesis"])
                for e in events if e["event"] in ("observations", "authorization", "begin", "finish")]
    return {
        "T1": (zero, t1), "T2": (t1, t1), "T3": (t1, t3), "T4": (t3, t3),
        "T5": (t5_before, pose(dead_pose)), "T6": (zero, zero),
        "T7": (t7, t7), "T8": (t5_before, p)
    }, [(m["mode"], m["state"], m["reason"], m["applied"], *pose(m)) for m in motions], verdicts


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("transcript", type=Path)
    parser.add_argument("--jsonl", type=Path)
    parser.add_argument("--legacy-attribution", action="store_true", help="Check pre-Prompt 3.1 transcripts")
    args = parser.parse_args()
    transcript = args.transcript.read_text(encoding="utf-8-sig")
    for expected in ("QNX framelock-qnx8 8.0.0", "hello_exit=0", "66/66 verifier cases passed",
                     "verifier_exit=0", "guest_harness_exit=0", "ssh_exit=0", "scp_exit=0"):
        require(expected in transcript, f"missing {expected}")
    runs = parse(transcript)
    require(list(runs) == ["repeat-a", "repeat-b"], "expected two fresh runs")
    first, trace_a, verdicts_a = check("repeat-a", runs["repeat-a"], args.legacy_attribution)
    _, trace_b, verdicts_b = check("repeat-b", runs["repeat-b"], args.legacy_attribution)
    require(trace_a == trace_b and verdicts_a == verdicts_b, "T9 normalized native traces differ")
    for test, (before, after) in first.items():
        print(f"{test} PASS {before} -> {after}")
    print(f"T9 PASS {len(trace_a)} identical logical ticks, {len(verdicts_a)} identical safety decisions,"
          f" final pose {trace_a[-1][-3:]}")
    if args.jsonl:
        with args.jsonl.open("w", encoding="utf-8", newline="\n") as output:
            for name, run in runs.items():
                for event in run["events"]:
                    output.write(json.dumps({"run": name, **event}, separators=(",", ":")) + "\n")


if __name__ == "__main__":
    main()
