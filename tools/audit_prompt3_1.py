"""Score preserved and current replay binaries on identical simulator inputs."""

import argparse
from collections import Counter
from pathlib import Path
from tempfile import TemporaryDirectory
import tomllib

from tools import run_experiments as replay


SEEDS = {"development": (211, 419), "holdout": (1571, 1879, 2081)}
TIMING = {"STALE", "EXPIRED", "CLOCK", "WINDOW", "FUTURE", "RECEIPT", "CAPTURE_ORDER"}


def hold_category(row):
    if row["commit"] or row["oracle"]["invalid_command"]:
        return None
    reason = row["observation_reason"]
    if reason in TIMING or row["grant_reason"] in TIMING or row["redeem_reason"] in TIMING:
        return "timing"
    if reason in {"RECOVERY_REQUIRED", "RECOVERY_PENDING"}:
        # A clean batch after an ordinary injected fault is eligible under the
        # oracle but still needs explicit revalidation under verifier policy.
        return "policy_recovery"
    if row["direct_detection"]:
        return "detection_false_positive"
    return "unexplained"


def evaluate(episodes, original, improved):
    config = tomllib.loads(replay.CONFIG.read_text())
    settings = replay.load(replay.SETTINGS)
    with TemporaryDirectory() as directory:
        fixture = Path(directory) / "episode.flx"
        for episode in episodes:
            for arm in ("Watchdog A", "Geometry B", "Original", "Improved"):
                if arm in ("Original", "Improved"):
                    cli = original if arm == "Original" else improved
                    outcomes = replay.candidate(episode, cli, fixture)
                else:
                    model = replay.watchdog if arm == "Watchdog A" else replay.registration_monitor
                    outcomes = list(replay.baseline(episode, model.evaluate, config, settings))
                    replay.require(outcomes == list(replay.baseline(episode, model.evaluate, config, settings)),
                                   f"Non-deterministic baseline: {arm}/{episode['id']}")
                rows = []
                latch_origin = None
                for tick, outcome in zip(episode["ticks"], outcomes, strict=True):
                    row = {**tick, **outcome, "arm": arm, "episode": episode["id"],
                           "family": episode["family"]}
                    row["hold_category"] = hold_category(row)
                    if "native_cli_events" in row:
                        observed = row["native_cli_events"][0]
                        if tick["begin"] and observed["epoch"] == tick["begin"]["epoch"]:
                            latch_origin = None
                        if observed["state"].startswith("HOLD_") and latch_origin is None:
                            latch_origin = {"tick": tick["tick"], "reason": observed["reason"],
                                            "oracle_invalid": tick["oracle"]["invalid_command"]}
                        row["latch_origin"] = latch_origin
                        row["revalidation_required"] = observed["state"].startswith("HOLD_") or (
                            observed["state"] == "REVALIDATING" and not outcome["recovered"])
                        row["sources_passed"] = all(source["reason"] == "AGREEMENT"
                                                    for source in observed["sources"])
                        row["geometry_passed"] = (all(pair["agree"] for pair in observed["pairs"])
                                                  if observed["pairs"] else None)
                        row["authorization_expired"] = "EXPIRED" in (row["grant_reason"], row["redeem_reason"])
                        row["prior_capture_expired"] = (observed["reason"] == "STALE" and
                                                        row["sources_passed"])
                    rows.append(row)
                yield rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("split", choices=("historical", *SEEDS))
    parser.add_argument("--original", type=Path, required=True)
    parser.add_argument("--improved", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    original, improved = args.original.resolve(), args.improved.resolve()
    replay.validate_corpus()
    if args.split == "historical":
        episodes = replay.load(replay.TEST)["episodes"]
    else:
        episodes = [replay.campaign.episode(family, seed) for family in replay.campaign.FAMILIES
                    for seed in SEEDS[args.split]]
    args.output.mkdir(parents=True, exist_ok=False)
    fixtures = args.output / "scenarios.json"
    replay.write(fixtures, {"episodes": episodes})
    inputs = [fixtures, original, improved, *replay.REQUIRED, Path(__file__),
              Path("tools/run_experiments.py"), *sorted(Path("sim").glob("*.py")),
              *sorted(Path("core").glob("*.[ch]")), Path("tools/replay.c")]
    replay.write(args.output / "freeze.json", {"split": args.split, "seeds": sorted(
        {episode["seed"] for episode in episodes}), "sha256": {
        str(path): replay.digest(path) for path in inputs}})
    scores = []
    with (args.output / "ticks.jsonl").open("w", encoding="utf-8", newline="\n") as raw:
        for rows in evaluate(replay.load(fixtures)["episodes"], original, improved):
            categories = Counter(row["hold_category"] for row in rows if row["hold_category"])
            counts = replay.count(rows)
            replay.require(sum(categories.values()) == counts["valid_blocked"], "unclassified hold count")
            scores.append({key: rows[0][key] for key in ("arm", "family", "episode")} |
                          counts | {"hold_categories": dict(categories)})
            raw.writelines(replay.jsontext(row) + "\n" for row in rows)
    replay.write(args.output / "scores.json", scores)


if __name__ == "__main__":
    main()
