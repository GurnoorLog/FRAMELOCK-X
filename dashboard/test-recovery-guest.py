"""Exercise the guided path against actual QNX, logging command and capture transitions."""

import argparse
import json
from pathlib import Path
from time import monotonic_ns, sleep

from gateway import Guest, Workbench, make_frame, pose, rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("artifacts", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    key = Path.home()/".ssh/id_ed25519"
    guest = Guest(key, 22280, args.output.with_suffix(".session"))
    guest.prepare(args.artifacts, "1")
    app = Workbench(guest)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", encoding="utf-8", newline="\n") as evidence:
        def emit(**data):
            evidence.write(json.dumps(data, separators=(",",":"))+"\n")
            evidence.flush()

        def action(name, reasons, commit=False, epoch=None):
            before = guest.status()
            if epoch is None and name in ("recovery-begin","recovery-collect","recovery-finish"):
                epoch = before["epoch"]
            start = monotonic_ns()
            data = app.live(name,epoch)
            frame = data["frames"][-1]
            emit(case=case, expected_epoch=epoch, elapsed_host_ns=monotonic_ns()-start,
                 frame=frame, status=data["status"])
            assert data["connected"], data["message"]
            result = frame["result"]
            assert not result["error"] and not result["outcome"], result
            assert (result["reason"] in reasons or frame["decision"].get("reason") in reasons)
            assert bool(result["allow"]) == commit, result
            assert pose(result) == pose(data["status"]), (result,data["status"])
            if not commit:
                assert pose(before) == pose(result) and before["last_command"] == result["last_command"], result
            return result, frame

        def batch(steps):
            """Run sub-150 ms test transitions in one guest shell, outside SSH think time."""
            before = guest.status()
            script = " && ".join(command for _,command in steps)
            events = rows(guest.call(Guest.capture(script)))
            captures = iter(e for e in events if e["event"]=="capture")
            decisions = iter(e for e in events if e["event"] in ("finish","observations"))
            replies = [e for e in events if e["event"]=="cli"]
            frames = []
            for (name,_),reply in zip(steps,replies,strict=True):
                decision = next(decisions)
                is_sample = name=="recovery-sample"
                assert decision["event"]==("observations" if is_sample else "finish"), decision
                evidence = [reply,decision]
                if is_sample:
                    evidence.append(next(captures))
                frame = make_frame(evidence,name,app.registration or [0,0,0],pose(before))
                result = frame["result"]
                assert not result["error"] and not result["outcome"] and not result["allow"], result
                assert pose(result)==pose(before) and result["last_command"]==before["last_command"]
                emit(case=case,frame=frame,status=result)
                frames.append(frame)
            return frames

        def begin():
            old_epoch = guest.status()["epoch"]
            result,_ = action("recovery-begin", {"RECOVERY_PENDING"})
            assert result["epoch"] == old_epoch+1 and result["recovery"] == 0
            return result["epoch"]

        def qualified():
            result,frame = action("recovery-collect", {"RECOVERY_PENDING"})
            assert result["recovery"] == 2
            captures = [e for e in frame["events"] if e["event"]=="capture"]
            assert len(captures)==2
            assert captures[0]["witness_capture_ns"]<captures[1]["witness_capture_ns"]
            assert captures[0]["witness_sequence"]+1==captures[1]["witness_sequence"]
            assert captures[0]["witness_epoch"]==captures[1]["witness_epoch"]==result["epoch"]
            return result

        def finished():
            result,frame = action("recovery-finish", {"RECOVERED"})
            assert result["state"] == "VERIFIED" and result["recovery"] == 2
            assert any(e["event"]=="finish" and e["reason"]=="RECOVERED" for e in frame["events"])

        try:
            case = "immediate"
            action("healthy", {"AGREEMENT"}, True)
            action("shared", {"WITNESS_DISAGREEMENT","AMBIGUOUS"})
            begin()
            qualified()
            finished()
            action("healthy", {"AGREEMENT"}, True)

            case = "superseded-operator-epoch"
            action("shared", {"WITNESS_DISAGREEMENT","AMBIGUOUS"})
            epoch = begin()
            qualified()
            for name in ("recovery-begin","recovery-collect","recovery-finish","healthy"):
                result,frame = action(name, {"EPOCH"}, epoch=epoch-1)
                assert result["epoch"]==epoch and result["recovery"]==2
                assert result["state"]=="REVALIDATING"
                assert not any(e["event"] in ("begin","finish","authorization","capture") for e in frame["events"])
            finished()
            action("healthy", {"AGREEMENT"}, True, epoch=epoch)

            case = "delayed-operator"
            action("shared", {"WITNESS_DISAGREEMENT","AMBIGUOUS"})
            begin()
            qualified()
            sleep(.35)
            finished()
            action("healthy", {"AGREEMENT"}, True)

            case = "finish-before-second"
            action("shared", {"WITNESS_DISAGREEMENT","AMBIGUOUS"})
            begin()
            steps = [(name,"./framelock_ctl "+name) for name in
                     ("recovery-sample","recovery-finish","recovery-sample")]
            first,early,second = [frame["result"] for frame in batch(steps)]
            assert first["recovery"]==1 and early["reason"]=="RECOVERY_PENDING"
            assert second["recovery"]==2
            finished()
            action("healthy", {"AGREEMENT"}, True)

            for case,expected in {
                "delay":"RECOVERY_PENDING", "missing":"WITNESS_MISSING", "stale":"WITNESS_STALE",
                "duplicate":"SEQUENCE", "calibration":"WITNESS_METADATA",
                "epoch":"WITNESS_METADATA", "disagreement":"WITNESS_DISAGREEMENT",
            }.items():
                action("shared", {"WITNESS_DISAGREEMENT","AMBIGUOUS"})
                begin()
                first,frame = batch([("recovery-sample","./framelock_ctl recovery-sample"),
                    ("recovery-sample",f": > recovery.{case} && ./framelock_ctl recovery-sample")])
                assert first["result"]["recovery"]==1
                result = frame["result"]
                assert result["reason"]==expected, result
                if case=="delay":
                    stamp = frame["decision"]["now_ns"]
                    capture = next(e for e in frame["events"] if e["event"]=="capture")
                    assert stamp-capture["witness_capture_ns"]>=45_000_000
                    assert result["recovery"]==2
                else:
                    assert result["recovery"]==0 and result["state"].startswith("HOLD")
                    action("recovery-finish", {"RECOVERY_REQUIRED"})
                    begin()
                    qualified()
                finished()
                action("healthy", {"AGREEMENT"}, True)

            case = "lost-reply-restart"
            prior = guest.status()
            guest.call(": > race.crash-committed")
            uncertain = app.live("healthy")
            frame = uncertain["frames"][-1]
            emit(case=case, frame=frame, status=None)
            assert not uncertain["connected"] and frame["result"]["outcome"]==2
            restarted = app.live("restart")
            status = restarted["status"]
            emit(case=case, frame=restarted["frames"][-1], status=status)
            assert restarted["connected"] and status["state"]=="INIT" and pose(status)!=pose(prior)
            assert status["last_command"] and status["instance"]!=prior["instance"]
            action("recovery-finish", {"EPOCH"})
            begin()
            qualified()
            finished()

            case = "client-reconnect"
            action("shared", {"WITNESS_DISAGREEMENT","AMBIGUOUS"})
            begin()
            qualified()
            attached = Guest(key, 22280, guest.session.with_suffix(".absent"))
            disconnected = Workbench(attached).live()
            assert not disconnected["connected"] and disconnected["status"] is None
            attached.session = guest.session
            status = Workbench(attached).live()["status"]
            assert status and status["state"]=="REVALIDATING" and status["recovery"]==2
            assert pose(status)==pose(guest.status())
            emit(case=case, status=status)
            finished()
            action("healthy", {"AGREEMENT"}, True)

            case = "restart-during-qualification"
            action("shared", {"WITNESS_DISAGREEMENT","AMBIGUOUS"})
            before = guest.status()
            epoch = begin()
            action("recovery-sample", {"RECOVERY_PENDING"})
            restarted = app.live("restart")
            status = restarted["status"]
            emit(case=case, frame=restarted["frames"][-1], status=status)
            assert restarted["connected"] and status["state"]=="INIT" and pose(status)==pose(before)
            assert status["epoch"]!=epoch and status["recovery"]==0
            action("recovery-finish", {"EPOCH"})
            begin()
            qualified()
            finished()
        finally:
            guest.call('for f in sensor.pid motion.pid safety.pid; do kill "$(cat "$f")" 2>/dev/null || :; done')
    print("PASS guided native revalidation, evidence timing, interruption and authoritative pose")


if __name__ == "__main__":
    main()
