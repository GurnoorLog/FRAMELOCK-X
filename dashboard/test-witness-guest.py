"""Native QNX witness tests in private guest directories; outputs can be replayed in the workbench."""
import argparse
import json
from pathlib import Path

from gateway import Guest, Workbench, pose


def main():
    p=argparse.ArgumentParser()
    p.add_argument("artifacts",type=Path)
    p.add_argument("output",type=Path)
    args=p.parse_args()
    guest=Guest(Path.home()/".ssh/id_ed25519",22280,args.output.with_suffix(".session"))
    app=Workbench(guest)
    guest.prepare(args.artifacts,"1")

    def act(action, reason, committed=False):
        data=app.live(action)
        assert data["connected"],data["message"]
        frame=data["frames"][-1]
        assert pose(data["status"])==pose(frame["result"]),frame
        assert frame["result"]["allow"]==committed,frame
        verdict=frame["decision"].get("witness",{}).get("reason",frame["result"]["reason"])
        assert verdict==reason,(action,verdict,frame)
        print(action,verdict,"pose",pose(data["status"]),flush=True)
        return data

    def recover():
        act("begin","RECOVERY_PENDING")
        result=act("finish","AGREEMENT")
        assert result["frames"][-1]["result"]["reason"]=="RECOVERED"

    def stop():
        guest.call('for f in safety.pid motion.pid sensor.pid; do kill "$(cat "$f")" 2>/dev/null || :; done')

    try:
        act("healthy","AGREEMENT",True)
        for scenario,reason in (("shared","WITNESS_DISAGREEMENT"),("witness-bad","WITNESS_DISAGREEMENT"),
                                ("witness-correlated","AGREEMENT"),
                                ("witness-stale","WITNESS_STALE"),("witness-lost","WITNESS_MISSING"),
                                ("witness-cal","WITNESS_METADATA")):
            before=pose(guest.status())
            denied=act(scenario,reason)
            assert pose(denied["status"])==before
            if scenario=="witness-correlated":
                assert denied["frames"][-1]["decision"]["reason"]=="AMBIGUOUS"
            replay=act("healthy","AGREEMENT")
            assert replay["frames"][-1]["result"]["reason"]=="RECOVERY_REQUIRED"
            recover()
            act("healthy","AGREEMENT",True)
        before=pose(guest.status())
        guest.call(": > race.crash-committed")
        loss=app.live("healthy")
        assert not loss["connected"] and loss["frames"][-1]["result"]["outcome"]==2
        assert app.live()["status"] is None
        restart=act("restart","STARTUP")
        assert pose(restart["status"])!=before and restart["status"]["last_command"]
        blocked=act("healthy","RECOVERY_REQUIRED" if restart["status"]["state"]!="INIT" else "STARTUP")
        assert pose(blocked["status"])==pose(restart["status"])
        recover()
        act("healthy","AGREEMENT",True)
        args.output.write_text("".join(json.dumps(frame,separators=(",",":"))+"\n" for frame in app.frames),
                               encoding="utf-8")
    finally:
        stop()
    guest.prepare(args.artifacts,"degenerate")
    try:
        app=Workbench(guest)
        act("healthy","WITNESS_UNOBSERVABLE")
    finally:
        stop()
    print("PASS native witness controls, authority pose, freshness, explicit recovery, lost reply and degeneracy")


if __name__=="__main__":
    main()
