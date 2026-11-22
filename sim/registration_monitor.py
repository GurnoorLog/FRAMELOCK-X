"""Baseline B: conventional fixed thresholds on transformed pose residuals."""

import math

from sim.baseline_quality import quality


def evaluate(observations, now, epoch, sessions, history, started, config, registration, settings):
    reason, limit = quality(observations, now, epoch, sessions, history, started, config)
    if reason != "AGREEMENT":
        return reason, limit
    positions = {o["source"]: tuple(map(float, o["pose"])) for o in observations}
    x, y, heading = positions[1]
    tx, ty, angle = registration
    c, s = math.cos(angle), math.sin(angle)
    positions[1] = (tx+c*x-s*y, ty+s*x+c*y, heading+angle)
    for a,b in settings["geometry_pairs"]:
        start, end = positions[a], positions[b]
        distance = math.hypot(start[0]-end[0], start[1]-end[1])
        rotation = abs(math.remainder(start[2]-end[2], 2*math.pi))
        if distance > settings["position_threshold_m"] or rotation > settings["heading_threshold_rad"]:
            return "GEOMETRY", limit
    return reason, limit
