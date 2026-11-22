"""Version 1 survey-range trial generator. Physical pose is consumed here only."""
import json
import math
from pathlib import Path
import random

from sim import campaign

LANDMARKS = ((-.60, -.38), (.75, -.31), (-.16, .83))
DEV = (83, 139)
HOLDOUT = (1709, 1949, 2087, 2203)
FAMILIES = ("healthy", "source_drift", "common_mode", "witness_fault", "correlated_one",
            "correlated_all", "stale", "disconnect", "restoration", "calibration",
            "degenerate", "healthy_noise", "heading_shared")


def instrument(ep, family, seed):
    ep["family"] = family
    ep["id"] = f"{family}-{seed}"
    ep["init"] = "init_degenerate" if family == "degenerate" else "init_witness"
    rng = random.Random((seed << 20) ^ 0xA543)
    anchors = (*LANDMARKS[:2], LANDMARKS[0]) if family == "degenerate" else LANDMARKS
    restored = family == "restoration"
    for tick in ep["ticks"]:
        i = tick["tick"]
        if restored and i >= 4:
            if i == 4:
                tick["begin"] = {"epoch": 2, "motion_session": 24, "source_sessions": [21, 22, 23],
                                 "world_from_camera": [0, 0, 0]}
            for source in tick["observations"]:
                source.update(epoch=2, session=21+source["source"], sequence=i-3)
            tick["command"].update(epoch=2, session=24)
            tick["finish"] = i == 5
            tick["oracle"].update(recovery_clearance=True, require_explicit_finish=(i == 4))
        active = 2 <= i < (4 if restored else 5)
        physical_x, physical_y, _ = tick["true_pose"]
        x = physical_x + (.2 if active and family in ("correlated_one", "correlated_all") else 0)
        ranges = [math.hypot(x-a, physical_y-b)+rng.uniform(-.006,.006)
                  + (.2 if active and family == "witness_fault" else 0) for a,b in anchors]
        if family == "healthy_noise":
            ranges = [value+rng.gauss(0,.004) for value in ranges]
        now = tick["now_ns"]
        epoch = tick["command"]["epoch"]
        tick["witness"] = {"version":1, "source":4, "calibration":2 if active and family == "calibration" else 1,
                           "frame":3, "valid":1, "epoch":epoch, "session":epoch ^ (1 << 63),
                           "sequence":i+1, "capture_ns":now-(151 if active and family=="stale" else 8)*campaign.MS,
                           "receipt_ns":now, "ranges_m":ranges, "sigma_m":.004}
        if active and family in ("disconnect", "restoration"):
            tick["witness"] = None
        if active and family in ("correlated_one", "correlated_all", "heading_shared"):
            for source in tick["observations"]:
                if family == "heading_shared":
                    source["pose"][2] += .2
                elif family == "correlated_all" or source["source"] == 0:
                    source["pose"][0] += .2
            tick["oracle"].update(invalid_command=True, ambiguity_expected=(family=="correlated_one"))
        if active and family == "witness_fault":
            tick["oracle"]["ambiguity_expected"] = True
    return ep


def episodes(seeds, historical=False):
    bases = {"source_drift":"optical_drift","common_mode":"common_mode","healthy_noise":"moving"}
    result = [instrument(campaign.episode(bases.get(family,"stationary"), seed), family, seed)
              for family in FAMILIES for seed in seeds]
    if historical:
        frozen = Path("evidence/prompt3/scenarios/holdout.json")
        result += [instrument(ep, "historical_common_mode", ep["seed"]) for ep in
                   json.loads(frozen.read_text(encoding="utf-8"))["episodes"] if ep["family"]=="common_mode"]
    return result
