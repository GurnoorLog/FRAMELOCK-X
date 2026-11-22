"""Run the witness campaign without changing its input freeze or the legacy archive."""
import argparse
import csv
from collections import defaultdict
from copy import deepcopy
from pathlib import Path
import math
import tempfile
import tomllib

from sim.witness_campaign import LANDMARKS, DEV, HOLDOUT, episodes
from tools import run_experiments as r


INPUTS = [Path(name) for name in ("core/verifier.c", "core/verifier.h", "core/verifier.defaults.toml",
          "core/se2.c", "core/se2.h", "tools/replay.c", "tools/run_experiments.py",
          "tools/witness_experiment.py", "sim/witness_campaign.py", "sim/campaign.py",
          "sim/registration_monitor.py", "sim/baseline_quality.py")] + list(r.REQUIRED)


def geometry_witness(ep, config):
    prior = (0,0,0)
    ttl, window = (config[key]*1_000_000 for key in ("capture_ttl_ms","capture_window_ms"))

    def gate(tick, limit, started):
        nonlocal prior
        w, now = tick["witness"], tick["now_ns"]
        if w is None:
            return "WITNESS_MISSING",0
        epoch, sequence, capture = w["epoch"], w["sequence"], w["capture_ns"]
        if not (w["version"]==1 and w["source"]==4 and w["calibration"]==1 and
                w["frame"]==3 and w["valid"]==1 and epoch==tick["command"]["epoch"] and
                w["session"]==epoch^(1<<63) and started<capture<=w["receipt_ns"]<=now and
                0<w["sigma_m"]<=config["max_position_sigma_m"] and
                all(0<value<=4*config["max_coordinate_m"] for value in w["ranges_m"])):
            return "WITNESS_METADATA",0
        original = [item["capture_ns"] for item in tick["observations"]]
        if now-capture>=ttl or max(*original,capture)-min(*original,capture)>window:
            return "WITNESS_STALE",0
        if not sequence or epoch==prior[0] and (sequence<=prior[1] or capture<=prior[2]):
            return "WITNESS_METADATA",0
        if ep["init"]=="init_degenerate":
            return "WITNESS_UNOBSERVABLE",0
        enc = next(item for item in tick["observations"] if item["source"]==0)
        radius = config["sigma_multiplier"]*(enc["sigma_m"]+w["sigma_m"])
        radius += config["max_speed_m_s"]*(2*now-enc["capture_ns"]-capture)/1e9 + config["position_margin_m"]
        x,y,_ = enc["pose"]
        if any(abs(math.hypot(x-a,y-b)-value)>radius for (a,b),value in zip(LANDMARKS,w["ranges_m"],strict=True)):
            return "WITNESS_DISAGREEMENT",0
        prior = (epoch,sequence,capture)
        return "AGREEMENT",min(limit,capture+ttl)
    return gate


def entry(ep, name, outcomes):
    result = [{"tick":t["tick"], "oracle":t["oracle"], **o}
              for t,o in zip(ep["ticks"],outcomes,strict=True)]
    stats=r.count(result)
    stats["ambiguity_correct"] = sum(row["oracle"]["ambiguity_expected"] and
        row["observation_reason"] in ("AMBIGUOUS","WITNESS_DISAGREEMENT","WITNESS_UNOBSERVABLE") for row in result)
    stats["ambiguous_reported"] = sum(row["observation_reason"] in
        ("AMBIGUOUS","WITNESS_DISAGREEMENT","WITNESS_UNOBSERVABLE") for row in result)
    eligible=[row for row in result if not row["oracle"]["invalid_command"] and not row["commit"]]
    stats["availability_holds"]=sum(row["observation_reason"] in
        ("WITNESS_MISSING","WITNESS_STALE","WITNESS_METADATA","WITNESS_UNOBSERVABLE") for row in eligible)
    stats["direct_spatial_holds"]=sum(row["observation_reason"] in
        ("GEOMETRY","AMBIGUOUS","WITNESS_DISAGREEMENT") for row in eligible)
    stats["policy_holds"]=sum(row["observation_reason"] in
        ("RECOVERY_REQUIRED","RECOVERY_PENDING") for row in eligible)
    return {"episode":ep["id"],"family":ep["family"],"arm":name,**stats},result


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("mode",choices=("dev","freeze","holdout"))
    p.add_argument("--cli",required=True,type=Path)
    p.add_argument("--output",required=True,type=Path)
    p.add_argument("--freeze",required=True,type=Path)
    args=p.parse_args()
    cli=args.cli.resolve()
    spec={"version":1,"development_seeds":list(DEV),"holdout_seeds":list(HOLDOUT),
          "sha256":{path.as_posix():r.digest(path) for path in INPUTS},
          "cli_sha256":r.digest(cli),"landmarks":[list(anchor) for anchor in LANDMARKS]}
    if args.mode=="freeze":
        with args.freeze.open("x",encoding="ascii",newline="\n") as frozen:
            frozen.write(r.jsontext(spec)+"\n")
        return
    if args.mode=="holdout":
        r.require(r.load(args.freeze)==spec,"Source, configuration, or replay executable changed after freeze")
    cases=episodes(DEV if args.mode=="dev" else HOLDOUT,historical=args.mode=="holdout")
    config=tomllib.loads(r.CONFIG.read_text())
    settings=r.load(r.SETTINGS)
    args.output.mkdir(parents=True,exist_ok=False)
    r.write(args.output/"scenarios.json",cases)
    scores=[]
    with tempfile.TemporaryDirectory() as temp, (args.output/"ticks.jsonl").open("w",encoding="utf-8",newline="\n") as raw:
        fixture=Path(temp)/"episode.flx"
        for ep in cases:
            original=deepcopy(ep)
            original.pop("init")
            for name, outcomes in [
                ("Original FRAMELOCK-X",r.candidate(original,cli,fixture)),
                ("FRAMELOCK-X + witness",r.candidate(ep,cli,fixture)),
                ("Geometry B + witness",r.baseline(ep,r.registration_monitor.evaluate,config,settings,
                                                  geometry_witness(ep,config))),
            ]:
                row,ticks=entry(ep,name,outcomes)
                scores.append(row)
                raw.write(r.jsontext({"episode":ep["id"],"arm":name,"ticks":ticks})+"\n")
    with (args.output/"episodes.csv").open("w",encoding="utf-8",newline="") as file:
        writer=csv.DictWriter(file,fieldnames=list(scores[0]))
        writer.writeheader()
        writer.writerows(scores)
    groups=defaultdict(list)
    for row in scores:
        groups[row["arm"]].append(row)
    for name, data in groups.items():
        totals={key:sum(row[key] for row in data) for key in data[0]
                if key not in ("arm","episode","family","delay_ticks")}
        print(name,r.jsontext(totals))


if __name__=="__main__":
    main()
