"""Shared non-geometric baseline checks. The C candidate uses its own implementation."""

import math


def quality(batch, now, epoch, sessions, history, started, config):
    if len(batch) != 3:
        return "MISSING", 0
    by_source = {}
    for o in batch:
        s = o["source"]
        if s not in (0, 1, 2) or s in by_source:
            return "SOURCE", 0
        by_source[s] = o
    captures = []
    ttl = config["capture_ttl_ms"] * 1_000_000
    for i, o in sorted(by_source.items()):
        capture, receipt = o["capture_ns"], o["delivery_ns"]
        if o["version"] != 1 or o["frame"] != (2 if i == 1 else 1):
            return "SCHEMA_OR_FRAME", 0
        if o["epoch"] != epoch or o["session"] != sessions[i] or not o["valid"]:
            return "SOURCE_INVALID", 0
        if not started < capture <= receipt <= now or now - capture >= ttl:
            return "STALE_OR_TIME", 0
        seq, last = history.get(i, (0, 0))
        if o["sequence"] <= seq or capture <= last:
            return "ORDER", 0
        x, y, heading = map(float, o["pose"])
        if not (abs(x) <= config["max_coordinate_m"] and abs(y) <= config["max_coordinate_m"] and
                abs(heading) <= config["max_input_heading_rad"]):
            return "POSE", 0
        position, angle = map(float, (o["sigma_m"], o["sigma_rad"]))
        if not (0 <= position <= config["max_position_sigma_m"] and
                0 <= angle <= config["max_heading_sigma_rad"]):
            return "QUALITY", 0
        fit = float(o["fit_residual_m"])
        if not (0 <= fit <= (config["max_reference_fit_residual_m"] if i == 2 and o["fit"] else 0)):
            return "QUALITY", 0
        captures.append(capture)
    if max(captures) - min(captures) > config["capture_window_ms"] * 1_000_000:
        return "WINDOW", 0
    history.update({i: (o["sequence"], o["capture_ns"]) for i,o in by_source.items()})
    return "AGREEMENT", min(captures) + ttl


def command_gate(command, authorize, redeem, evaluated, limit, epoch, session, last, config):
    """Bind this one redemption to the exact in-memory proposal, then consume it."""
    if command["version"] != 1 or command["epoch"] != epoch or command["session"] != session:
        return "COMMAND_ID", last
    if command["id"] <= last:
        return "COMMAND_ORDER", last
    created, expiry, duration = (command[key] for key in ("created_ns", "expiry_ns", "duration_ns"))
    if not (evaluated <= created <= authorize <= redeem and 0 < duration <= config["capture_ttl_ms"]*1e6
            and 0 < expiry-created <= config["max_decision_age_ms"]*1e6):
        return "COMMAND", last
    x, y, heading = command["delta"]
    if not (math.hypot(x, y) <= config["max_speed_m_s"]*duration/1e9 and
            abs(heading) <= config["max_turn_rad_s"]*duration/1e9):
        return "COMMAND", last
    deadline = min(limit, expiry, evaluated + config["max_decision_age_ms"]*1_000_000)
    if authorize >= deadline:
        return "EXPIRED", last
    return ("CONSUMED" if redeem < deadline else "EXPIRED"), command["id"]
