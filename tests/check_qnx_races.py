"""Check pose and authorization outcomes in a native simulator race transcript."""

import argparse
import json
from pathlib import Path


EXPECTED = {
    "pre-request": ("STALE", {3}),
    "crash-reply": ("STALE", {3, 260}),
    "stall-reply": ("STALE", {260}),
    "post-grant": ("EXPIRED", {0}),
    "stale-acquisition": ("RECOVERY_REQUIRED", {0}),
    "malformed-float": ("RECOVERY_REQUIRED", {0}),
}


def require(condition, detail):
    if not condition:
        raise ValueError(detail)


def pose(event):
    return tuple(event[key] for key in ("x_m", "y_m", "heading_rad"))


def check(name, lines):
    events = [json.loads(line) for line in lines if line.startswith("{")]
    motion = [event for event in events if event["event"] == "motion"]
    poses = [event for event in events if event.get("action") == "pose"]
    reason, errors = EXPECTED[name]
    require(len(motion) == (7 if name == "post-grant" else 2), f"{name}: missing or extra ticks")
    require(len(poses) == (4 if name == "post-grant" else 2), f"{name}: missing pose queries")
    before, challenged = motion[:2]
    require(before["applied"] == 1 and before["check_ns"] < before["expiry_ns"],
            f"{name}: healthy control failed")
    require(challenged["applied"] == 0 and challenged["reason"] == reason and challenged["error"] in errors,
            f"{name}: unexpected challenged decision")
    require(pose(before) == pose(challenged) == pose(poses[0]) == pose(poses[1]), f"{name}: pose changed")
    if name == "post-grant":
        finishes = [event for event in events if event.get("action") == "finish"]
        require(len(finishes) == 1 and finishes[0]["reason"] == "RECOVERED" and finishes[0]["recovery"] == 2,
                "post-grant: explicit recovery failed")
        require(all(event["applied"] == 0 and pose(event) == pose(before) for event in motion[2:-1])
                and pose(poses[2]) == pose(before), "post-grant: motion resumed early")
        require(motion[-1]["applied"] == 1 and motion[-1]["epoch"] == finishes[0]["epoch"]
                and pose(motion[-1]) == pose(poses[-1]) != pose(before), "post-grant: motion failed to resume")
    print(f"{name} PASS ({reason}, errno {challenged['error']})")


def check_transaction(name, lines):
    events = [json.loads(line) for line in lines if line.startswith("{")]
    motion = [event for event in events if event["event"] == "motion"]
    poses = [event for event in events if event.get("action") == "pose"]
    commits = [event for event in events if event["event"] == "authorization" and event["allow"]]
    restarted = name in {"pre-request", "crash-reply", "post-grant", "commit-no-reply"}
    before_exit_commit = name in {"post-grant", "commit-no-reply"}
    require(len(motion) == (7 if restarted else 2) and len(poses) == (4 if restarted else 2),
            f"{name}: missing or extra motion or pose events")
    before, challenged = motion[:2]
    require(before["applied"] == 1 and before["check_ns"] < before["expiry_ns"],
            f"{name}: healthy control failed")
    require(len(commits) == 1 + restarted + before_exit_commit,
            f"{name}: unexpected number of authoritative commits")
    require(pose(poses[0]) == pose(before) == pose(commits[0]), f"{name}: initial pose mismatch")
    expected = pose(commits[1]) if before_exit_commit else pose(before)
    tick = next(e for e in events if e.get("action") == "healthy" and e["command"] == challenged["command"])
    if before_exit_commit:
        commit = commits[1]
        identity = ("command_epoch", "command_session", "command")
        require(all(commit[k] == challenged[k] for k in identity) and
                0 < commit["commit_ns"] < commit["expiry_ns"] and expected != pose(before),
                f"{name}: missing pre-exit commit evidence")
        if name == "post-grant":
            require(challenged["applied"] == 1 and tick["outcome"] == 0 and pose(poses[1]) == expected,
                    f"{name}: inconsistent completed reply")
        else:
            require(challenged["applied"] == 0 and tick["outcome"] == poses[1]["outcome"] == 2 and
                    pose(poses[1]) == pose(before), f"{name}: lost reply was not marked unknown")
    else:
        reason, errors = EXPECTED[name]
        require(challenged["applied"] == 0 and challenged["reason"] == reason and
                challenged["error"] in errors and pose(poses[1]) == expected,
                f"{name}: rejected or interrupted proposal changed pose")
    if restarted:
        require("old_safety_exit=137" in lines and len(poses) == 4, f"{name}: missing restart evidence")
        snapshot = next(e for e in events if e.get("action") == "safety")
        established = commits[1] if before_exit_commit else commits[0]
        require((snapshot["last_epoch"], snapshot["last_session"], snapshot["last_command"]) ==
                (established["command_epoch"], established["command_session"], established["command"]) and
                pose(snapshot) == pose(poses[2]) == expected, f"{name}: recovery lost committed state")
        old = next(e for e in events if e.get("action") == "old")
        require(old["reason"] == "EPOCH" and old["allow"] == 0 and pose(old) == expected,
                f"{name}: old request unexpectedly succeeded")
        if before_exit_commit:
            require(all(motion[2][key] == established[key] for key in identity),
                    f"{name}: retry did not use the exact interrupted or completed command")
        finish = next(e for e in events if e.get("action") == "finish")
        require(finish["reason"] == "RECOVERED" and finish["recovery"] == 2 and
                all(e["applied"] == 0 and pose(e) == expected for e in motion[2:-1]) and
                motion[-1]["applied"] == 1 and motion[-1]["epoch"] == finish["epoch"] and
                pose(poses[-1]) == pose(commits[-1]) != expected, f"{name}: unsafe restart sequence")
    print(f"{name} PASS (pre-exit commit {int(before_exit_commit)}, client outcome {tick['outcome']})")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("transcript", type=Path)
    lines = parser.parse_args().transcript.read_text(encoding="utf-8-sig").splitlines()
    require("guest_race_exit=0" in lines and "ssh_exit=0" in lines, "guest run did not complete")
    names = [line.split()[1] for line in lines if line.startswith("BEGIN_RACE ")]
    current = "commit-no-reply" in names
    expected = set(EXPECTED) | ({"commit-no-reply"} if current else set())
    require(len(names) == len(expected) and set(names) == expected, "unexpected guest cases")
    for name in names:
        start = lines.index(f"BEGIN_RACE {name}")
        end = lines.index(f"END_RACE {name}", start + 1)
        (check_transaction if current else check)(name, lines[start+1:end])


if __name__ == "__main__":
    main()
