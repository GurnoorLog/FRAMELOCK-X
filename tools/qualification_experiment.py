"""Versioned operational qualification for the current witness survey."""

import argparse
import csv
from copy import deepcopy
import math
from pathlib import Path
import random
import tempfile
import tomllib

from sim import registration_monitor
from tools import coverage_experiment as coverage, run_experiments as runner
from tools import witness_experiment as witness


BASE = "abc9f45"
DEVELOPMENT = (6673, 6947)
HOLDOUT = (7013, 7253, 7507, 7753, 8011, 8273)
ARM_NAMES = ("Original FRAMELOCK-X", "Strict witness / current operator schedule",
             "Strict witness / guided schedule", "Geometry B / matched guided schedule")
POSITIONS = tuple(i*.05 for i in range(-2,3))
OFFSETS_M = (0,.01,.02,.025,.03,.04,.05,.06)
DIRECTIONS = tuple(range(0,360,45))
FRESH_AGE_S = .008
NOISE = {"zero":(0.,0.),"nominal":(.002,.006),"doubled witness":(.002,.012)}


def csv_file(path, records):
    with path.open("w",encoding="utf-8",newline="") as data:
        writer = csv.DictWriter(data,fieldnames=list(records[0]))
        writer.writeheader()
        writer.writerows(records)


def directional(seeds, config):
    anchors = coverage.LAYOUTS[coverage.BASE]
    nominal_sigma = coverage.SIGMA
    limit = config["sigma_multiplier"]*(.005+nominal_sigma)
    limit += 2*config["max_speed_m_s"]*FRESH_AGE_S + config["position_margin_m"]
    for x in POSITIONS:
        for y in POSITIONS:
            ranges = [math.hypot(x-a,y-b) for a,b in anchors]
            J = [((x-a)/r,(y-b)/r) for (a,b),r in zip(anchors,ranges,strict=True)]
            xx = sum(u*u for u,v in J)
            yy = sum(v*v for u,v in J)
            xy = sum(u*v for u,v in J)
            weak = (math.degrees(.5*math.atan2(2*xy,xx-yy))+90) % 180
            rank, minimum, _, condition, gain = coverage.geometry((x,y),anchors,[nominal_sigma]*3)
            for label,(encoder_amplitude,range_amplitude) in NOISE.items():
                for seed in seeds:
                    rng = random.Random(seed)
                    for direction in DIRECTIONS:
                        dx,dy = math.cos(math.radians(direction)),math.sin(math.radians(direction))
                        encoder_noise = [rng.uniform(-1,1)*encoder_amplitude for _ in range(2)]
                        range_noise = [rng.uniform(-1,1)*range_amplitude for _ in anchors]
                        for offset in OFFSETS_M:
                            p = (x+offset*dx+encoder_noise[0],y+offset*dy+encoder_noise[1])
                            residual = max(abs(math.hypot(p[0]-a,p[1]-b)-r-n)
                                           for (a,b),r,n in zip(anchors,ranges,range_noise,strict=True))
                            yield {"x_m":x,"y_m":y,"seed":seed,"noise":label,"direction_deg":direction,
                                   "offset_m":offset,"rank":rank,"sigma_min_per_m":minimum,
                                   "condition":condition,"weak_axis_deg":weak,"linear_gain_m":gain,
                                   "limit_m":limit,"max_residual_m":residual,"detected":int(residual>limit)}


def schedule(ep, delay):
    """Keep samples and proposal timestamps fixed. Vary the operator finish schedule."""
    result = deepcopy(ep)
    begins = [i for i,t in enumerate(result["ticks"]) if t["begin"]]
    for t in result["ticks"]:
        t["finish"] = any(t["tick"]==begin+delay for begin in begins)
    return result


def paired(seeds, cli, destination, config):
    settings = runner.load(runner.SETTINGS)
    scores = []
    with tempfile.TemporaryDirectory() as temp, (destination/"ticks.jsonl").open(
            "w",encoding="utf-8",newline="\n") as raw:
        fixture = Path(temp)/"native.flx"
        scenarios = []
        for source in coverage.corpus(seeds,coverage.LAYOUTS[coverage.BASE]):
            guided = schedule(source,1)
            slow = schedule(source,2)
            original = {k:v for k,v in slow.items() if k!="init"}
            geometry = runner.baseline(guided,registration_monitor.evaluate,config,settings,
                                       witness.geometry_witness(guided,config))
            outcomes = (runner.candidate(original,cli,fixture),runner.candidate(slow,cli,fixture),
                        runner.candidate(guided,cli,fixture),
                        coverage.explicit(guided,geometry,config["recovery_sets"]))
            scenarios.append({"measurements":source,"legacy_finishes":[t["tick"] for t in slow["ticks"] if t["finish"]],
                              "guided_finishes":[t["tick"] for t in guided["ticks"] if t["finish"]]})
            for label,ep,result in zip(ARM_NAMES,(original,slow,guided,guided),outcomes,strict=True):
                score,trace = coverage.scored(ep,label,result)
                # Count every scripted window that commits before an observed finish,
                # including intermediate ticks and windows whose requests fail.
                awaiting, premature = False, 0
                for tick,row in zip(ep["ticks"],trace,strict=True):
                    if tick["begin"]:
                        awaiting = True
                    if row["recovered"]:
                        awaiting = False
                    if awaiting and row["commit"]:
                        premature += 1
                        awaiting = False
                score["early_resume"] = premature
                scores.append(score)
                raw.write(runner.jsontext({"episode":ep["id"],"ticks":trace,"arm":label})+"\n")
        runner.write(destination/"scenarios.json",scenarios)
    csv_file(destination/"episodes.csv",scores)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode",choices=("dev","freeze","holdout"))
    parser.add_argument("--cli",required=True,type=Path)
    parser.add_argument("--freeze",required=True,type=Path)
    parser.add_argument("--output",required=True,type=Path)
    args = parser.parse_args()
    sources = [Path(__file__).resolve().relative_to(Path.cwd()),Path("tools/coverage_experiment.py"),
               *witness.INPUTS]
    spec = {"version":3,"base":BASE,"development":DEVELOPMENT,"holdout":HOLDOUT,
            "legacy_finish_delay_ticks":2,"guided_finish_delay_ticks":1,"arms":ARM_NAMES,
            "positions_m":POSITIONS,"offsets_m":OFFSETS_M,"directions_deg":DIRECTIONS,
            "acquisition_age_s":FRESH_AGE_S,"noise_amplitudes_m":NOISE,
            "cli_sha256":runner.digest(args.cli),"sha256":{p.as_posix():runner.digest(p) for p in sources}}
    if args.mode=="freeze":
        with args.freeze.open("x",encoding="ascii",newline="\n") as manifest:
            manifest.write(runner.jsontext(spec)+"\n")
        return
    if args.mode=="holdout":
        runner.require(runner.jsontext(runner.load(args.freeze))==runner.jsontext(spec),"Freeze mismatch")
    args.output.mkdir(parents=True,exist_ok=False)
    config = tomllib.loads(runner.CONFIG.read_text())
    seeds = DEVELOPMENT if args.mode=="dev" else HOLDOUT
    rows = list(directional(seeds,config))
    assert all(row["rank"]==2 and (row["offset_m"]!=0 or not row["detected"]) for row in rows)
    csv_file(args.output/"directional.csv",rows)
    paired(seeds,args.cli.resolve(),args.output,config)


if __name__=="__main__":
    main()
