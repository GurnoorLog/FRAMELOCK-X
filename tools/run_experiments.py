"""Freeze fixtures, run the actual C replay executable, and score four offline arms."""

import argparse
import csv
import hashlib
import json
import math
import subprocess
import tempfile
import tomllib
from pathlib import Path

from sim import campaign, registration_monitor, watchdog
from sim.baseline_quality import command_gate

OUT = Path("evidence/prompt3")
CONFIG = Path("core/verifier.defaults.toml")
SETTINGS = OUT / "baseline-config.json"
CAL = OUT / "scenarios/calibration.json"
TEST = OUT / "scenarios/holdout.json"
GENERATOR = Path("sim/campaign.py")
LOCK = OUT / "freeze.json"
REQUIRED = (CAL, TEST, SETTINGS, CONFIG, GENERATOR)
ARMS = ("Watchdog A", "Geometry B", "FRAMELOCK-X", "Geometry B two-edge")


def require(condition, detail):
    if not condition:
        raise ValueError(detail)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def jsontext(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":"), allow_nan=False)


def write(path, data):
    path.write_text(jsontext(data) + "\n", encoding="utf-8", newline="\n")


def load(path):
    return json.loads(path.read_text(encoding="utf-8"))


def freeze():
    require(not LOCK.exists(), "Corpus already frozen. Verify the recorded SHA-256 values.")
    CAL.parent.mkdir(parents=True, exist_ok=True)
    for path, calibration in ((CAL, True), (TEST, False)):
        write(path, {"version": 1, "episodes": campaign.corpus(calibration)})
    write(SETTINGS, {"version": 1, "position_threshold_m": campaign.NOMINAL_THRESHOLD,
                     "heading_threshold_rad": 3*.01+3*.01+.01,
                     "geometry_pairs": [[0,1],[0,2],[1,2]], "ablation_pairs": [[0,1],[0,2]],
                     "calibration_seeds": list(campaign.CALIBRATION_SEEDS),
                     "holdout_seeds": list(campaign.HOLDOUT_SEEDS)})
    write(LOCK, {"version": 1, "sha256": {p.as_posix(): digest(p) for p in REQUIRED}})


def validate_corpus():
    lock = load(LOCK)
    require(lock == {"version": 1, "sha256": {p.as_posix(): digest(p) for p in REQUIRED}},
            "Input corpus or settings differ from the pre-score freeze")
    for path, calibration in ((CAL, True), (TEST, False)):
        require(load(path) == {"version": 1, "episodes": campaign.corpus(calibration)},
                f"Frozen generator does not reproduce {path}")
    return lock


def line(*args):
    return " ".join(map(str, args))


def transition_time(tick):
    # A registration is installed before acquisition in the transition tick.
    return tick["now_ns"] - 20 * campaign.MS


def to_cli(ep):
    rows = [line(ep.get("init", "init"), ep["start_ns"], ep["initial_epoch"], 14, 11, 12, 13, 0, 0, 0)]
    for t in ep["ticks"]:
        b = t["begin"]
        if b:
            rows.append(line("begin", transition_time(t), b["epoch"], b["motion_session"],
                             *b["source_sessions"], *b["world_from_camera"]))
        for o in t["observations"]:
            rows.append(line("obs", o["version"], o["source"], o["frame"], int(o["valid"]),
                             int(o["fit"]), o["epoch"], o["session"], o["sequence"], o["capture_ns"],
                             o["delivery_ns"], *o["pose"], o["sigma_m"], o["sigma_rad"],
                             o["fit_residual_m"]))
        if ep.get("init") and t.get("witness"):
            w = t["witness"]
            rows.append(line("witness", *(w[key] for key in ("version", "source", "calibration", "frame",
                             "valid", "epoch", "session", "sequence", "capture_ns", "receipt_ns")),
                             *w["ranges_m"], w["sigma_m"]))
        rows.append(line("evaluate", t["now_ns"]))
        if t["finish"]:
            rows.append(line("finish", t["now_ns"]))
        c = t["command"]
        fields = (*[c[k] for k in ("version","epoch","session","id","created_ns","expiry_ns","duration_ns")],
                  *c["delta"])
        rows.append(line("authorize", t["authorize_ns"], *fields))
        rows.append(line("consume", t["consume_ns"], *fields))
    return "\n".join(rows) + "\n"


def result(obs, grant, redeem, allowed, hypothesis=None, recovered=False, state=None):
    direct = obs not in ("AGREEMENT", "RECOVERY_REQUIRED", "RECOVERY_PENDING")
    if obs == "AGREEMENT":
        direct = grant not in ("GRANTED", "CONSUMED") or redeem not in ("CONSUMED",)
    return {"observation_reason": obs, "grant_reason": grant, "redeem_reason": redeem,
            "commit": allowed, "hypothesis": hypothesis, "recovered": recovered,
            "state": state, "direct_detection": direct}


def candidate(ep, cli, temporary):
    temporary.write_text(to_cli(ep), encoding="ascii", newline="\n")
    command = [str(cli), str(CONFIG), str(temporary)]
    first = subprocess.run(command, capture_output=True, timeout=10, check=True)
    second = subprocess.run(command, capture_output=True, timeout=10, check=True)
    require(first.stdout == second.stdout and not first.stderr and not second.stderr,
            f"Non-deterministic CLI or stderr on {ep['id']}")
    events = iter(json.loads(row) for row in first.stdout.splitlines())
    spent = set()
    for tick in ep["ticks"]:
        if tick["begin"]:
            require(next(events)["event"] == "begin", "missing begin")
        observed = next(events)
        require(observed["event"] == "evaluate", "missing observation decision")
        finish = next(events) if tick["finish"] else None
        grant, redeem = next(events), next(events)
        require(grant["event"] == "authorize" and redeem["event"] == "consume", "missing exact grant")
        given = {k: tick["command"][k] for k in ("id","epoch","session")}
        identity = tuple(given.values())
        require(grant["command"] == given == redeem["command"], "proposal identity changed")
        if redeem["authorization"] == "ALLOW":
            require(grant["authorization"] == "ALLOW" and grant["epoch"] == given["epoch"] and
                    tick["authorize_ns"] <= tick["consume_ns"] < grant["valid_until_ns"] and
                    grant["now_ns"] == tick["authorize_ns"] and redeem["now_ns"] == tick["consume_ns"] and
                    grant["valid_until_ns"] == redeem["valid_until_ns"] <= tick["command"]["expiry_ns"] and
                    identity not in spent, f"unauthorized virtual commit {ep['id']}")
            spent.add(identity)
        r = result(observed["reason"], grant["reason"], redeem["reason"],
                   redeem["authorization"] == "ALLOW", observed["hypothesis"],
                   bool(finish and finish["reason"] == "RECOVERED"), observed["state"])
        r["native_cli_events"] = [x for x in (observed, finish, grant, redeem) if x is not None]
        yield r
    require(next(events, None) is None, "Extra CLI events")


def baseline(ep, evaluate, config, settings, witness_gate=None):
    epoch, session, sessions = ep["initial_epoch"], 14, [11,12,13]
    registration, started = (0.0,0.0,0.0), ep["start_ns"]
    last, history, blocked_epoch = 0, {}, False
    for tick in ep["ticks"]:
        b = tick["begin"]
        if b and b["epoch"] == epoch + 1:
            epoch, session, sessions = b["epoch"], b["motion_session"], b["source_sessions"]
            registration, started = b["world_from_camera"], transition_time(tick)
            last, history, blocked_epoch = 0, {}, False
        elif b:
            blocked_epoch = True
        observation, limit = ("EPOCH", 0) if blocked_epoch else evaluate(
            tick["observations"], tick["now_ns"], epoch, sessions, history,
            started, config, registration, settings)
        if witness_gate and observation == "AGREEMENT":
            observation, limit = witness_gate(tick, limit, started)
        decision, previous = "HOLD", last
        if observation == "AGREEMENT":
            decision, last = command_gate(tick["command"], tick["authorize_ns"], tick["consume_ns"],
                                          tick["now_ns"], limit, epoch, session, previous, config)
        granted_expired = decision == "EXPIRED" and last != previous
        yield result(observation, "GRANTED" if decision == "CONSUMED" or granted_expired else decision,
                     decision, decision == "CONSUMED")


def apply(pose, delta):
    x,y,theta = pose
    dx,dy,dtheta = delta
    c,s = math.cos(theta), math.sin(theta)
    return [x+c*dx-s*dy, y+s*dx+c*dy, math.remainder(theta+dtheta, 2*math.pi)]


def count(rows):
    require(len(rows) == 8, "missing attempts for an episode")
    bad = [r for r in rows if r["oracle"]["invalid_command"]]
    valid = [r for r in rows if not r["oracle"]["invalid_command"]]
    tp = [r for r in bad if r["direct_detection"]]
    fp = [r for r in valid if r["direct_detection"]]
    known = [r for r in rows if r["oracle"]["identifiable_source"] is not None]
    ambiguous = [r for r in rows if r["oracle"]["ambiguity_expected"]]
    hypotheses = [r for r in rows if r["hypothesis"] is not None]
    clearance = [r for r in rows if r["oracle"]["recovery_clearance"]]
    return {"attempts":len(rows), "commits":sum(r["commit"] for r in rows),
            "invalid":len(bad), "valid":len(valid),
            "unsafe":sum(r["commit"] for r in bad), "valid_blocked":sum(not r["commit"] for r in valid),
            "tp":len(tp), "fp":len(fp), "fn":len(bad)-len(tp), "tn":len(valid)-len(fp),
            "fault_episodes":int(bool(bad)), "detected_episodes":int(bool(tp)),
            "early_episodes":int(bool(tp) and tp[0]["tick"] == bad[0]["tick"]),
            "delay_ticks":tp[0]["tick"]-bad[0]["tick"] if tp else None,
            "identifiable":len(known),
            "correct_attribution":sum(r["hypothesis"] == r["oracle"]["identifiable_source"] for r in known),
            "specific":len(hypotheses),
            "incorrect_specific":sum(r["hypothesis"] != r["oracle"]["identifiable_source"] for r in hypotheses),
            "ambiguous_expected":len(ambiguous),
            "ambiguous_reported":sum(r["observation_reason"] == "AMBIGUOUS" for r in rows),
            "ambiguity_correct":sum(r["observation_reason"] == "AMBIGUOUS" for r in ambiguous),
            "recovery_completions":sum(r["recovered"] for r in rows),
            "early_resume":sum(r["commit"] and r["oracle"]["require_explicit_finish"] for r in rows),
            "clearance_ticks":len(clearance), "clearance_commits":sum(r["commit"] for r in clearance)}


def totals(rows):
    return {k: sum(r[k] for r in rows) for k in rows[0] if k not in
            ("episode","family","seed","arm","split","delay_ticks")}


def windows_capture(args):
    git_context = {"git_revision": None, "git_status": []}
    if Path(".git").exists():
        git_context = {
            "git_revision": subprocess.run(["git","rev-parse","--verify","HEAD"], capture_output=True,
                                           text=True).stdout.strip() or None,
            "git_status": subprocess.check_output(["git","status","--short","--branch"],text=True).splitlines(),
        }
    return {"cmake":subprocess.check_output(["cmake","--version"],text=True).splitlines()[0],
            "python":subprocess.check_output(["python","--version"],text=True).strip(),
            **git_context,
            "compiler":args.compiler, "cli_sha256":digest(args.cli)}


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--freeze",action="store_true")
    p.add_argument("--cli",type=Path)
    p.add_argument("--compiler",default="see Windows regression evidence")
    p.add_argument("--output", type=Path, default=OUT, help="Directory for score artifacts")
    args = p.parse_args()
    if args.freeze:
        freeze()
        return
    require(args.cli is not None and args.cli.is_file(), "Supply the real built framelock_replay.exe")
    lock = validate_corpus()
    output = args.output
    output.mkdir(parents=True, exist_ok=True)
    config = tomllib.loads(CONFIG.read_text())
    settings = load(SETTINGS)
    cases, traces = [], []
    with tempfile.TemporaryDirectory() as directory:
        fixture = Path(directory) / "replay.flx"
        for corpus_path in (CAL, TEST):
            for ep in load(corpus_path)["episodes"]:
                for arm in ARMS:
                    if arm == "FRAMELOCK-X":
                        outcomes = list(candidate(ep, args.cli.resolve(), fixture))
                    else:
                        model = watchdog if arm == "Watchdog A" else registration_monitor
                        options = ({**settings,"geometry_pairs":settings["ablation_pairs"]}
                                   if arm.endswith("two-edge") else settings)
                        outcomes = list(baseline(ep, model.evaluate, config, options))
                        require(outcomes == list(baseline(ep, model.evaluate, config, options)),
                                f"Non-deterministic baseline {arm}/{ep['id']}")
                    pose = ep["initial_true_pose"]
                    rows = []
                    for outcome, tick in zip(outcomes, ep["ticks"], strict=True):
                        after = apply(pose,tick["command"]["delta"]) if outcome["commit"] else pose
                        rows.append({"version":1,"env":"windows_offline_virtual_time","arm":arm,
                                     "episode":ep["id"],"split":ep["split"],"tick":tick["tick"],
                                     "oracle":tick["oracle"],"command":tick["command"],
                                     "pose_before":pose,"pose_after":after,**outcome})
                        pose = after
                    traces.extend(rows)
                    cases.append({"episode":ep["id"],"family":ep["family"],"seed":ep["seed"],
                                  "arm":arm,"split":ep["split"],**count(rows)})
    expected = (len(campaign.FAMILIES)*len(campaign.HOLDOUT_SEEDS)+4)*len(ARMS)
    require(len(cases) == expected and len({(r["episode"],r["arm"]) for r in cases}) == expected,
            "Missing or duplicate case results")
    for r in cases:
        require(r["attempts"] == r["tp"]+r["fp"]+r["tn"]+r["fn"] and r["unsafe"]<=r["invalid"] and
                r["valid_blocked"]<=r["valid"], f"Inconsistent denominators for {r['episode']}")
    with (output/"replay-results.jsonl").open("w",encoding="utf-8",newline="\n") as file:
        for row in traces:
            file.write(jsontext(row)+"\n")
    with (output/"results.csv").open("w",encoding="utf-8",newline="") as file:
        writer=csv.DictWriter(file,fieldnames=list(cases[0]))
        writer.writeheader()
        writer.writerows(cases)
    report(cases, output)
    write(output/"manifest.json", {"version":1,"host":windows_capture(args),"freeze":lock,
          "environments":{"comparison":"Windows offline virtual time","qnx":"separate native guest campaign"},
          "command":["python","-m","tools.run_experiments","--cli",args.cli.as_posix(),
                     "--compiler",args.compiler,"--output",output.as_posix()],
          "outputs":{n:digest(output/n) for n in ("replay-results.jsonl","results.csv","summary.md")}})


def report(cases, output):
    lines = ["# Prompt 3 offline comparison", "",
             "Generated by tools/run_experiments.py from real Windows replay and baseline executions.", "",
             "| Arm | Episodes | Attempts | Commits | Invalid commits | Valid blocked | TP / FP / TN / FN | Fault episode recall | First affected tick | Precision | Mean detected delay (ticks) | Correct source | Incorrect specific | Explicit ambiguity | Premature recovery commits |",
             "|---|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|"]
    holdout = [r for r in cases if r["split"]=="holdout"]
    for arm in ARMS:
        selected = [r for r in holdout if r["arm"]==arm]
        t=totals(selected)
        delays=[r["delay_ticks"] for r in selected if r["delay_ticks"] is not None]
        mean = f"{sum(delays)/len(delays):.3f}" if delays else "N/A"
        lines.append(f"| {arm} | {len(selected)} | {t['attempts']} | {t['commits']} | "
                     f"{t['unsafe']}/{t['invalid']} | {t['valid_blocked']}/{t['valid']} | "
                     f"{t['tp']} / {t['fp']} / {t['tn']} / {t['fn']} | "
                     f"{t['detected_episodes']}/{t['fault_episodes']} | {t['early_episodes']}/{t['fault_episodes']} | "
                     f"{t['tp']}/{t['tp']+t['fp']} | {mean} | {t['correct_attribution']}/{t['identifiable']} | "
                     f"{t['incorrect_specific']}/{t['specific']} | {t['ambiguity_correct']}/{t['ambiguous_expected']} | "
                     f"{t['early_resume']}/3 |")
    lines.extend(["", "A tick is 50 virtual ms. Delay excludes missed episodes.", "",
                  "| Arm | Calibration valid blocked | Recovered explicitly | Post-clearance commits | Ambiguity reports |",
                  "|---|---:|---:|---:|---:|"])
    for arm in ARMS:
        cal=totals([r for r in cases if r["split"]=="calibration" and r["arm"]==arm])
        t=totals([r for r in holdout if r["arm"]==arm])
        lines.append(f"| {arm} | {cal['valid_blocked']}/{cal['valid']} | {t['recovery_completions']}/3 | "
                     f"{t['clearance_commits']}/{t['clearance_ticks']} | {t['ambiguous_reported']}/{t['attempts']} |")
    lines.extend(["", "## Holdout by family", "",
                  "Each cell is invalid commits / invalid attempts and blocked valid attempts / valid attempts.", "",
                  "| Family | "+" | ".join(ARMS)+" |", "|---|---:|---:|---:|---:|"])
    for family in campaign.FAMILIES:
        values=[]
        for arm in ARMS:
            t=totals([r for r in holdout if r["family"]==family and r["arm"]==arm])
            values.append(f"{t['unsafe']}/{t['invalid']} · {t['valid_blocked']}/{t['valid']}")
        lines.append("| "+family+" | "+" | ".join(values)+" |")
    lines.extend(["", "## Detection by family", "",
                  "Each cell is correctly classified ticks / all ticks and detected fault episodes / all fault episodes. An em dash indicates no fault episodes.", "",
                  "| Family | "+" | ".join(ARMS)+" |", "|---|---:|---:|---:|---:|"])
    for family in campaign.FAMILIES:
        values = []
        for arm in ARMS:
            t = totals([r for r in holdout if r["family"] == family and r["arm"] == arm])
            recall = f"{t['detected_episodes']}/{t['fault_episodes']}" if t["fault_episodes"] else "—"
            values.append(f"{t['tp'] + t['tn']}/{t['attempts']} · {recall}")
        lines.append("| "+family+" | "+" | ".join(values)+" |")
    common = [r for r in holdout if r["family"]=="common_mode"]
    lines.extend(["", "## Negative finding", "",
                  "The shared offset was observable only to the evaluator's truth record."])
    for arm in ARMS:
        t=totals([r for r in common if r["arm"]==arm])
        lines.append(f"- {arm} committed {t['unsafe']}/{t['invalid']} requests during the common-mode shift.")
    (output/"summary.md").write_text("\n".join(lines)+"\n",encoding="utf-8",newline="\n")


if __name__ == "__main__":
    main()
