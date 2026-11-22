"""Paired spatial coverage and recovery audit. All alternative policies are offline."""

import argparse
import csv
from pathlib import Path
import math
import random
import tempfile
import tomllib

from sim import campaign, registration_monitor, witness_campaign as w
from tools import run_experiments as r, witness_experiment as v1


FAMILIES = ("healthy", "healthy_noise", "common_mode", "translation_near", "translation_edge",
            "heading_shared", "correlated_one", "correlated_all", "witness_fault",
            "disconnect", "stale", "calibration", "repeated_recovery")
DEV = (541, 613, 727)
HOLDOUT = (3079, 3251, 3541, 3761, 4093, 4373)
BASE = "Current survey"
LAYOUTS = {
    BASE: w.LANDMARKS,
    "Equilateral 0.75 m": tuple((round(.75*math.cos(a), 12), round(.75*math.sin(a), 12))
                               for a in (math.pi/2, 7*math.pi/6, 11*math.pi/6)),
    "Rebalanced third": (*w.LANDMARKS[:2], (.02, .83)),
}
CORE = (.10, .005)
STRESS = (2., .04)
SIGMA = .004
WEAK_RATIO = .25
RELEASE = "edf8403ecef53b759231ca713f07b66613bcac4c"
ARMS = ("Original FRAMELOCK-X", "FRAMELOCK-X strict", "Geometry B automatic",
        "Geometry B explicit", "Geometry B explicit / equilateral",
        "Geometry B explicit / rebalanced")


def geometry(point, anchors, sigma):
    """Rank, weighted singular values, condition and weakest local linear gain."""
    rows = []
    for (a,b), uncertainty in zip(anchors, sigma, strict=True):
        dx, dy = point[0]-a, point[1]-b
        distance = math.hypot(dx,dy)
        if distance < 1e-12:
            return None  # The norm is not differentiable at a landmark.
        rows.append((dx/(distance*uncertainty),dy/(distance*uncertainty)))
    xx = sum(x*x for x,_ in rows)
    yy = sum(y*y for _,y in rows)
    xy = sum(x*y for x,y in rows)
    maximum = math.sqrt((xx+yy+math.hypot(xx-yy,2*xy))/2)
    determinant = sum((x*v-y*u)**2 for i,(x,y) in enumerate(rows) for u,v in rows[i+1:])
    minimum = math.sqrt(determinant)/maximum
    rank = 2 if minimum > maximum*1e-12 else 1
    return rank, minimum, maximum, maximum/minimum if rank==2 else None, 1/minimum if rank==2 else None


def grid(anchors, extent, step):
    count = round(extent/step)
    for j in range(-count,count+1):
        for i in range(-count,count+1):
            point = (round(i*step,12),round(j*step,12))
            yield point, geometry(point,anchors,[SIGMA]*3)


def placement():
    assert geometry((0,0), ((-1,0),(1,0),(2,0)), [SIGMA]*3)[0] == 1
    assert geometry(w.LANDMARKS[0], w.LANDMARKS, [SIGMA]*3) is None
    equilateral = geometry((0,0), LAYOUTS["Equilateral 0.75 m"], [SIGMA]*3)
    assert math.isclose(equilateral[1], math.sqrt(1.5)/SIGMA)
    return max((label for label in LAYOUTS if label!=BASE),
               key=lambda label: min(value[1] for _,value in grid(LAYOUTS[label],*CORE) if value))


def plot(destination):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    import numpy as np

    with (destination/"coverage.csv").open("w",newline="",encoding="utf-8") as file:
        writer = csv.writer(file)
        writer.writerow(("layout","domain","x_m","y_m","rank","sigma_min_per_m",
                         "sigma_max_per_m","condition","linear_gain_m"))
        summary = []
        fig, axes = plt.subplots(3, 4, figsize=(17,10), layout="constrained")
        for row,(label,anchors) in enumerate(LAYOUTS.items()):
            for name,spec in (("core",CORE),("stress",STRESS)):
                samples = list(grid(anchors,*spec))
                for (x,y),value in samples:
                    writer.writerow((label,name,x,y,*(value or (None,)*5)))
                defined = [(p,v) for p,v in samples if v is not None]
                weak = min(defined,key=lambda item:item[1][1])
                worst = max(((p,v[3]) for p,v in defined if v[3] is not None),key=lambda item:item[1])
                summary.append({"layout":label,"domain":name,"samples":len(samples),
                                "undefined":len(samples)-len(defined),"rank_2":sum(v[0]==2 for _,v in defined),
                                "weak_location_m":weak[0],"min_sigma_per_m":weak[1][1],
                                "max_linear_gain_mm":1000*weak[1][4] if weak[1][4] else None,
                                "worst_condition":worst[1],"worst_condition_location_m":worst[0],
                                "below_quarter_ideal":sum(v[1] < WEAK_RATIO*math.sqrt(1.5)/SIGMA for _,v in defined)})
            fields = ((CORE,1,"Core minimum singular value (1/m)",1),
                      (STRESS,0,"Stress-grid rank",1),(STRESS,3,"Stress-grid condition number",1),
                      (STRESS,4,"Stress-grid linear gain (mm)",1000))
            for col,(spec,field,title,scale) in enumerate(fields):
                extent, step = spec
                size = 2*round(extent/step)+1
                values = np.array([v[field]*scale if v and v[field] is not None else np.nan
                                   for _,v in grid(anchors,*spec)]).reshape(size,size)
                ax = axes[row,col]
                if field==1:
                    limits = {"vmin":200,"vmax":math.sqrt(1.5)/SIGMA}
                elif field==0:
                    limits = {"vmin":0,"vmax":2}
                elif field==3:
                    limits = {"vmin":1,"vmax":8}
                else:
                    limits = {"vmin":3,"vmax":20}
                heat = ax.imshow(values, origin="lower", extent=(-extent-step/2,extent+step/2,
                                 -extent-step/2,extent+step/2), cmap="viridis",**limits)
                if col:
                    ax.scatter(*zip(*anchors),marker="+",color="white",s=50,label="Landmarks")
                    ax.add_patch(plt.Rectangle((-.1,-.1),.2,.2,fill=False,edgecolor="white",lw=1))
                ax.set(title=f"{label}\n{title}",xlabel="World X (m)",ylabel="World Y (m)")
                fig.colorbar(heat,ax=ax,ticks=[0,1,2] if field==0 else None)
        fig.savefig(destination/"coverage.png",dpi=150)
        plt.close(fig)
    r.write(destination/"coverage-summary.json",summary)


def corpus(seeds, anchors):
    for seed in seeds:
        for family in FAMILIES:
            source_family = "common_mode" if family.startswith("translation_") else (
                "healthy" if family=="repeated_recovery" else family)
            base = {"common_mode":"common_mode","healthy_noise":"moving"}.get(source_family,"stationary")
            ep = w.instrument(campaign.episode(base,seed),source_family,seed)
            ep.update(id=f"{family}-{seed}",family=family)
            rng = random.Random(seed ^ 0x452)
            px,py = rng.uniform(-.06,.06), rng.uniform(-.085,.085)
            angle = rng.uniform(-math.pi,math.pi)
            epoch, began = 1, 0
            for t in ep["ticks"]:
                i = t["tick"]
                active = 2<=i<5
                x,y,_ = t["true_pose"]
                shift = .2 if active and source_family in ("correlated_one","correlated_all") else 0
                packet = t["witness"]
                if family=="repeated_recovery":
                    if i in (1,4):
                        packet = None
                if packet:
                    packet["ranges_m"] = [
                        math.hypot(x+px+shift-a,y+py-b) + measured - math.hypot(x+shift-c,y-d)
                        for (a,b),(c,d),measured in zip(anchors,w.LANDMARKS,packet["ranges_m"],strict=True)]
                t["witness"] = packet
                for o in t["observations"]:
                    dx,dy = px,py
                    if active and family.startswith("translation_"):
                        amplitude = .030 if family=="translation_near" else .043
                        dx += amplitude*math.cos(angle)-.2
                        dy += amplitude*math.sin(angle)
                    o["pose"][0] += dx
                    o["pose"][1] += dy
                t["true_pose"][:2] = [x+px,y+py]
                begin_ticks = (2,5) if family=="repeated_recovery" else (
                    (5,) if family in ("common_mode","correlated_one","disconnect","stale",
                                         "calibration","witness_fault") else ())
                if i in begin_ticks:
                    began, epoch = i, epoch+1
                    t["begin"] = {"epoch":epoch,"motion_session":10*epoch+4,
                        "source_sessions":[10*epoch+j for j in (1,2,3)],"world_from_camera":[0,0,0]}
                if epoch>1:
                    t["command"].update(epoch=epoch, session=10*epoch+4)
                    for o in t["observations"]:
                        o.update(epoch=epoch,session=10*epoch+1+o["source"],sequence=i-began+1)
                    if packet:
                        packet.update(epoch=epoch,session=epoch^(1<<63),sequence=i-began+1)
                    t["finish"] = i in (began,began+1)
                    t["oracle"].update(recovery_clearance=i in (began,began+1),
                                       require_explicit_finish=i==began)
            yield ep


def witness_gate(ep, config, anchors):
    # Reuse v1's packet, freshness and sequence checks with the current survey.
    # The alternate survey uses the same checks and thresholds on its own ranges.
    if anchors==w.LANDMARKS:
        return v1.geometry_witness(ep,config)
    prior = v1.geometry_witness(ep,config)
    ident = tuple(anchors)

    def gate(tick, limit, started):
        packet = tick["witness"]
        if packet is None:
            return prior(tick,limit,started)
        assert all(0<value<4*config["max_coordinate_m"] for value in packet["ranges_m"])
        # Shift measured and predicted by the same amount to preserve residuals.
        x,y,_ = tick["observations"][0]["pose"]
        adjusted = [value+math.hypot(x-c,y-d)-math.hypot(x-a,y-b)
                    for (a,b),(c,d),value in zip(ident,w.LANDMARKS,packet["ranges_m"],strict=True)]
        assert min(adjusted)>0 and max(adjusted)<4*config["max_coordinate_m"]
        return prior({**tick,"witness":{**packet,"ranges_m":adjusted}},limit,started)
    return gate


def explicit(ep, automatic, samples):
    """Offline gate over Geometry B. Unique command IDs and no retries in this corpus."""
    held, eligible = False, None
    for tick,outcome in zip(ep["ticks"],automatic,strict=True):
        reason = outcome["observation_reason"]
        if tick["begin"]:
            # All scripted begins target known faults for both comparable arms.
            assert held
            eligible = 0
        if reason!="AGREEMENT":
            held, eligible = True, None
        elif held:
            if eligible is not None:
                eligible += 1
            recovered = tick["finish"] and eligible is not None and eligible>=samples
            reason = "RECOVERY_PENDING" if eligible is not None else "RECOVERY_REQUIRED"
            if recovered:
                held, eligible = False, None
                outcome = {**outcome,"recovered":True,"observation_reason":reason}
            else:
                outcome = r.result(reason,"HOLD","HOLD",False)
        yield outcome


def scored(ep, label, outcome):
    data, trace = v1.entry(ep,label,list(outcome))
    data["seed"] = ep["seed"]
    starts = [t["tick"] for t in ep["ticks"] if t["begin"]]
    durations = []
    resumes = []
    failed = 0
    for begin,end in zip(starts,[*starts,len(trace)][1:],strict=True):
        window = trace[begin:end]
        first_commit = next((row for row in window if row["commit"]),None)
        if first_commit:
            resumes.append(first_commit["tick"]-begin)
        for t,row in zip(ep["ticks"][begin:end],window,strict=True):
            if row["recovered"]:
                durations.append(t["tick"]-begin)
                break
            if t["finish"] and label!=ARMS[2]:
                failed += 1
    data.update(recovery_windows=len(starts),finish_failures=failed,
                recovery_delays=" ".join(map(str,durations)),resume_delays=" ".join(map(str,resumes)),
                correct=data["tp"]+data["tn"])
    return data, trace


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode",choices=("dev","freeze","holdout"))
    parser.add_argument("--cli",type=Path,required=True)
    parser.add_argument("--output",type=Path,required=True)
    parser.add_argument("--freeze",type=Path,required=True)
    args = parser.parse_args()
    spec = {"version":2,"baseline_commit":RELEASE,"development":DEV,"holdout":HOLDOUT,
            "cli_sha256":r.digest(args.cli),"layouts":LAYOUTS,"selected":placement(),
            "core_grid_m":CORE,"stress_grid_m":STRESS,"sigma_m":SIGMA,
            "stress_flag_fraction_ideal":WEAK_RATIO,"arms":ARMS,
            "sha256":{p.as_posix():r.digest(p) for p in [Path(__file__).resolve().relative_to(Path.cwd()),*v1.INPUTS]}}
    if args.mode=="freeze":
        with args.freeze.open("x",encoding="ascii",newline="\n") as file:
            file.write(r.jsontext(spec)+"\n")
        return
    if args.mode=="holdout":
        r.require(r.jsontext(r.load(args.freeze))==r.jsontext(spec),"Freeze mismatch")
    config = tomllib.loads(r.CONFIG.read_text())
    settings = r.load(r.SETTINGS)
    args.output.mkdir(parents=True,exist_ok=False)
    if args.mode=="dev":
        plot(args.output)
    seeds = DEV if args.mode=="dev" else HOLDOUT
    scenarios = list(zip(*(corpus(seeds,anchors) for anchors in LAYOUTS.values()),strict=True))
    r.write(args.output/"scenarios.json",scenarios)
    scores = []
    with tempfile.TemporaryDirectory() as temp, (args.output/"ticks.jsonl").open(
            "w",encoding="utf-8",newline="\n") as raw:
        fixture = Path(temp)/"episode.flx"
        for ep,*alternates in scenarios:
            for alternate in alternates:
                for t,u in zip(ep["ticks"],alternate["ticks"],strict=True):
                    assert {k:v for k,v in t.items() if k!="witness"}=={k:v for k,v in u.items() if k!="witness"}
            control = {key:value for key,value in ep.items() if key!="init"}
            auto = list(r.baseline(ep,registration_monitor.evaluate,config,settings,witness_gate(ep,config,w.LANDMARKS)))
            others = [r.baseline(alternate,registration_monitor.evaluate,config,settings,
                                 witness_gate(alternate,config,anchors))
                      for alternate,anchors in zip(alternates,list(LAYOUTS.values())[1:],strict=True)]
            outcomes = (r.candidate(control,args.cli.resolve(),fixture),
                        r.candidate(ep,args.cli.resolve(),fixture),auto,
                        explicit(ep,auto,config["recovery_sets"]),
                        *(explicit(ep,other,config["recovery_sets"]) for other in others))
            for label,outcome in zip(ARMS,outcomes,strict=True):
                score,trace = scored(ep,label,outcome)
                scores.append(score)
                raw.write(r.jsontext({"episode":ep["id"],"arm":label,"ticks":trace})+"\n")
    with (args.output/"episodes.csv").open("w",encoding="utf-8",newline="") as file:
        writer = csv.DictWriter(file,fieldnames=list(scores[0]))
        writer.writeheader()
        writer.writerows(scores)


if __name__=="__main__":
    main()
