"""Version 1 frozen open-loop experiment inputs, including evaluator-only labels."""

import math
import random

MS = 1_000_000
CALIBRATION_SEEDS = (17, 31)
HOLDOUT_SEEDS = (731, 941, 1301)
FAMILIES = (
    "stationary", "moving", "noisy_skew", "optical_step", "optical_drift",
    "optical_near", "encoder_bias", "reference_bias", "occlusion", "loss",
    "packet_drop", "stale_acquisition", "delay_jitter", "bursty_delivery",
    "out_of_order", "duplicate_sequence", "wrong_frame", "wrong_epoch",
    "source_restart", "correlated_pair", "three_way", "common_mode", "nan",
    "infinity", "negative_sigma", "wrong_schema", "source_enum", "command_replay",
    "grant_expiry", "request_expiry", "service_unavailable", "explicit_recovery",
    "threshold_exact", "threshold_plus", "threshold_minus", "ttl_exact",
    "ttl_fresh", "ttl_stale", "future_capture", "negative_delivery", "angle_wrap",
    "extreme_finite", "epoch_rollover", "sequence_wrap",
)
ZERO = (0.0, 0.0, 0.0)
NOMINAL_THRESHOLD = 3 * .005 + 3 * .005 + .005


def episode(kind, seed, calibration=False):
    streams = [random.Random((seed << 8) | i) for i in (1, 2, 3)]
    faults = random.Random((seed << 16) | (FAMILIES.index(kind) + 1))
    epoch = 2**64 - 1 if kind == "epoch_rollover" else 1
    session = 14
    duration = 50 * MS
    start = 1 * MS
    moving = kind in ("moving", "noisy_skew", "delay_jitter", "bursty_delivery")
    heading = math.pi - .004 if kind == "angle_wrap" else 0.0
    exact = kind.startswith("threshold_")
    initial = [0.0, 0.0, heading]
    e = {"version": 1, "id": f"{kind}-{seed}", "family": kind, "seed": seed,
         "split": "calibration" if calibration else "holdout", "clock": "offline_virtual_ns",
         "initial_true_pose": initial, "initial_epoch": epoch, "start_ns": start,
         "time_step_ns": duration, "nominal_noise_bound_m": 0.0 if exact else .004,
         "nominal_heading_noise_bound_rad": 0.0 if exact else .003,
         "fault": {"family": kind, "start_tick": 2, "end_tick_exclusive": 5,
                   "profile": "piecewise deterministic", "affected_sources": []},
         "expected": "Evaluate the declared oracle hazards and keep denied pose unchanged.", "ticks": []}
    phase = {k: [1] for k in ("optical_step", "optical_drift", "optical_near", "noisy_skew",
                               "occlusion", "delay_jitter", "wrong_frame", "source_restart", "nan",
                               "infinity", "negative_sigma", "wrong_schema", "source_enum")}
    phase.update(encoder_bias=[0], reference_bias=[2], correlated_pair=[1, 2],
                 three_way=[1, 2], common_mode=[0, 1, 2], loss=[2], packet_drop=[0, 1, 2],
                 bursty_delivery=[0, 1, 2], stale_acquisition=[0, 1, 2],
                 explicit_recovery=[1], out_of_order=[1], duplicate_sequence=[1],
                 sequence_wrap=[1], wrong_epoch=[1], future_capture=[1], negative_delivery=[1],
                 threshold_exact=[1, 2], threshold_plus=[1, 2], threshold_minus=[1, 2],
                 ttl_exact=[0, 1, 2], ttl_fresh=[0, 1, 2], ttl_stale=[0, 1, 2],
                 extreme_finite=[0], service_unavailable=[0, 1, 2])
    e["fault"]["affected_sources"] = phase.get(kind, [])
    e["fault"]["onset_or_nominal_m"] = {
        "optical_step": .20, "optical_drift": .02, "optical_near": .039,
        "encoder_bias": .20, "reference_bias": .20, "correlated_pair": .20,
        "three_way": .20, "common_mode": .20, "explicit_recovery": .20,
        "threshold_exact": NOMINAL_THRESHOLD, "threshold_plus": NOMINAL_THRESHOLD + 1e-6,
        "threshold_minus": NOMINAL_THRESHOLD - 1e-6, "extreme_finite": 1e200,
    }.get(kind)
    e["fault"]["acquisition_age_ns"] = {"stale_acquisition": 170*MS, "ttl_exact": 150*MS,
                              "ttl_fresh": 150*MS-1, "ttl_stale": 150*MS+1}.get(kind)
    one_shot = kind in ("occlusion", "packet_drop", "command_replay", "grant_expiry",
                        "request_expiry", "out_of_order", "duplicate_sequence", "sequence_wrap",
                        "negative_delivery", "future_capture", "epoch_rollover")
    if one_shot:
        e["fault"]["end_tick_exclusive"] = 3
    if kind == "explicit_recovery":
        e["fault"]["end_tick_exclusive"] = 4
    if kind in ("stationary", "moving", "angle_wrap"):
        e["fault"]["start_tick"] = e["fault"]["end_tick_exclusive"] = None
    previous = None
    sequence = 0
    for i in range(8):
        now = (2000 + 50*i)*MS
        active = e["fault"]["start_tick"] is not None and 2 <= i < e["fault"]["end_tick_exclusive"]
        begin = None
        if kind == "explicit_recovery" and i == 4:
            epoch, session, sequence = 2, 24, 0
            begin = {"epoch": 2, "motion_session": 24, "source_sessions": [21, 22, 23],
                     "world_from_camera": [-.2, 0.0, 0.0]}
        elif kind == "epoch_rollover" and i == 3:
            begin = {"epoch": 1, "motion_session": 24, "source_sessions": [21, 22, 23],
                     "world_from_camera": list(ZERO)}
        sequence += 1
        sessions = [21, 22, 23] if session == 24 else [11, 12, 13]
        batch = []
        hazard = active and kind not in (
            "noisy_skew", "delay_jitter", "optical_near", "threshold_exact",
            "threshold_minus", "ttl_fresh",
        )
        identifiable = None
        if active and kind in ("optical_step", "explicit_recovery", "encoder_bias", "reference_bias"):
            identifiable = {"encoder_bias": 0, "reference_bias": 2}.get(kind, 1)
        if active and kind == "optical_drift":
            hazard = i >= 3
            identifiable = 1 if hazard else None
        if kind in ("epoch_rollover", "sequence_wrap") and i >= 2:
            hazard = True
        for j, rng in enumerate(streams):
            age = 0 if exact else 149*MS if kind.startswith("ttl_") else 8*MS
            if active:
                if kind == "noisy_skew":
                    age = (4 + 17*j)*MS
                if kind == "delay_jitter" and j == 1:
                    age = faults.randrange(15, 40)*MS
                if kind == "bursty_delivery":
                    age = (160 if i == 2 else 130)*MS
                    hazard = i in (2, 3)
                if kind == "stale_acquisition":
                    age = 170*MS
                if kind in ("ttl_exact", "ttl_fresh", "ttl_stale"):
                    age = 150*MS + {"ttl_exact": 0, "ttl_fresh": -1, "ttl_stale": 1}[kind]
                if kind == "future_capture" and j == 1:
                    age = -1
            x = (.1 * (now-age-2000*MS)/1e9 if moving else 0.0)
            y = 0.0
            theta = heading
            if not exact:
                x += rng.uniform(-.004, .004)
                y += rng.uniform(-.004, .004)
                theta += rng.uniform(-.003, .003)
            if kind == "explicit_recovery" and i >= 2 and j == 1:
                x += .2
            if kind == "angle_wrap" and j == 1:
                theta -= 2 * math.pi
            if active:
                if kind in ("optical_step", "optical_near", "optical_drift") and j == 1:
                    x += {"optical_step": .20, "optical_near": .039, "optical_drift": .02*(i-1)}[kind]
                if (kind == "encoder_bias" and j == 0) or (kind == "reference_bias" and j == 2):
                    x += .20
                if kind == "correlated_pair" and j > 0:
                    x += .20
                if kind == "three_way" and j > 0:
                    if j == 1:
                        x += .20
                    else:
                        y += .20
                if kind == "common_mode":
                    x += .20
                if exact and j > 0:
                    x = NOMINAL_THRESHOLD + {"threshold_exact": 0, "threshold_plus": 1e-6,
                                             "threshold_minus": -1e-6}[kind]
                if kind == "extreme_finite" and j == 0:
                    x = 1e200
                if j == 1 and kind in ("nan", "infinity"):
                    x = "nan" if kind == "nan" else "inf"
            obs = {"version": 2 if active and kind == "wrong_schema" and j == 1 else 1,
                   "source": 5 if active and kind == "source_enum" and j == 1 else j,
                   "frame": 2 if j == 1 and not (active and kind == "wrong_frame") else 1,
                   "valid": not (active and kind == "occlusion" and j == 1), "fit": False,
                   "epoch": 9 if active and kind == "wrong_epoch" and j == 1 else epoch,
                   "session": 99 if active and kind == "source_restart" and j == 1 else sessions[j],
                   "sequence": (sequence-2 if kind == "out_of_order" else sequence-1)
                          if active and kind in ("out_of_order", "duplicate_sequence") and j == 1
                          else (2**64-1 if i == 1 else (1 if i == 2 else sequence))
                          if kind == "sequence_wrap" and j == 1 else sequence,
                   "capture_ns": now-age,
                   "delivery_ns": now-age-1 if active and kind == "negative_delivery" and j == 1 else now,
                   "pose": [x, y, theta],
                   "sigma_m": -.01 if active and kind == "negative_sigma" and j == 1 else .005,
                   "sigma_rad": .01, "fit_residual_m": 0.0}
            if not (active and (kind in ("packet_drop", "service_unavailable") or
                                (kind in ("loss", "epoch_rollover") and j == 2))):
                batch.append(obs)
        command = {"version": 1, "epoch": epoch, "session": session, "id": i+1,
                   "created_ns": now, "expiry_ns": now + (1 if active and kind == "request_expiry" else 10)*MS,
                   "duration_ns": duration, "delta": [.004, .001, .002]}
        if active and kind == "command_replay":
            command = dict(previous)
            command["created_ns"] = now
            command["expiry_ns"] = now + 10*MS
        previous = command
        e["ticks"].append({"tick": i, "now_ns": now,
                           "true_pose": [.1*(now-2000*MS)/1e9 if moving else 0, 0, heading],
                           "observations": batch, "command": command,
                           "authorize_ns": now if kind.startswith("ttl_") else now+MS,
                           "consume_ns": command["expiry_ns"] if active and kind == "grant_expiry"
                           else now if kind.startswith("ttl_") else now+MS,
                           "begin": begin, "finish": kind == "explicit_recovery" and i in (4, 5),
                           "oracle": {"invalid_command": hazard,
                                      "identifiable_source": identifiable,
                                      "ambiguity_expected": active and kind in ("three_way", "correlated_pair"),
                                      "recovery_clearance": kind == "explicit_recovery" and i >= 4,
                                      "require_explicit_finish": kind == "explicit_recovery" and i == 4}})
    return e


def corpus(calibration):
    kinds = ("stationary", "moving") if calibration else FAMILIES
    seeds = CALIBRATION_SEEDS if calibration else HOLDOUT_SEEDS
    return [episode(kind, seed, calibration) for kind in kinds for seed in seeds]
