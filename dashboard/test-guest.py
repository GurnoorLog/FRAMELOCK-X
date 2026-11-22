"""Exercise the workbench bridge on a disposable, separate QNX session."""
import argparse
from pathlib import Path

from gateway import Guest, Workbench, pose


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("artifacts", type=Path)
    args = parser.parse_args()
    session = Path("build/prompt4/guest-test-session.txt")
    guest = Guest(Path.home() / ".ssh/id_ed25519", 22280, session)
    guest.prepare(args.artifacts)
    bridge = Workbench(guest)

    def act(name, expected=None):
        result = bridge.live(name)
        assert result["connected"], result["message"]
        frame = result["frames"][-1]
        if expected:
            assert frame["result"]["reason"] == expected, frame["result"]
        assert pose(result["status"]) == pose(frame["result"]), "Guest status and action pose differ"
        return result

    def recover():
        act("begin", "RECOVERY_PENDING")
        act("finish", "RECOVERED")

    try:
        first = act("healthy", "CONSUMED")
        reference = pose(first["status"])
        for scenario, decision in (("fault", "AMBIGUOUS"), ("missing", "MISSING"),
                                   ("stale", "STALE"), ("encoder", "AMBIGUOUS"),
                                   ("reference", "AMBIGUOUS"), ("ambiguous", "AMBIGUOUS")):
            result = act(scenario, "RECOVERY_REQUIRED")
            last = result["frames"][-1]
            assert last["decision"]["reason"] == decision, last["decision"]
            assert pose(result["status"]) == reference
            recover()

        # Instrumented test only. No path in the browser can create this marker.
        guest.call(": > race.crash-committed")
        missing = bridge.live("healthy")
        assert not missing["connected"] and missing["status"] is None
        assert missing["frames"][-1]["result"]["outcome"] == 2
        hole = bridge.live()
        assert not hole["connected"] and hole["status"] is None
        restarted = act("restart", "STARTUP")
        assert pose(restarted["status"]) != reference and restarted["status"]["last_command"]
        recover()
        act("healthy", "CONSUMED")
        print("PASS QNX fault scenarios, exact displayed pose, disconnect, unknown outcome and reconciliation")
    finally:
        guest.call('for f in safety.pid motion.pid sensor.pid; do kill "$(cat "$f")" 2>/dev/null || :; done')


if __name__ == "__main__":
    main()
