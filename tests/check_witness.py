"""Deterministic portable witness boundaries, using the real C replay verifier."""
import argparse
from copy import deepcopy
import math
from pathlib import Path
from tempfile import TemporaryDirectory

from sim.witness_campaign import episodes
from tools import run_experiments as r


def test(cli):
    cases={ep["family"]:ep for ep in episodes((83,))}
    with TemporaryDirectory() as tmp:
        path=Path(tmp)/"witness.flx"

        def run(ep):
            return list(r.candidate(ep,cli,path))

        healthy=cases["healthy"]
        assert all(o["commit"] for o in run(healthy))
        for key,value in (("version",2),("source",5),("frame",2),("calibration",2),
                          ("sigma_m",0),("sigma_m","nan"),("epoch",2),("session",11),
                          ("sequence",0),("valid",2),("ranges_m",[1,1,"inf"])):
            ep=deepcopy(healthy)
            ep["ticks"][0]["witness"][key]=value
            assert run(ep)[0]["observation_reason"]=="WITNESS_METADATA",(key,value)
        for family,reason in (("common_mode","WITNESS_DISAGREEMENT"),("witness_fault","WITNESS_DISAGREEMENT"),
                              ("stale","WITNESS_STALE"),("disconnect","WITNESS_MISSING"),
                              ("calibration","WITNESS_METADATA"),("correlated_one","AMBIGUOUS")):
            o=run(cases[family])[2]
            assert o["observation_reason"]==reason and not o["commit"],(family,o)
        assert not any(o["commit"] for o in run(cases["degenerate"]))
        assert run(cases["degenerate"])[0]["observation_reason"]=="WITNESS_UNOBSERVABLE"
        for family in ("correlated_all","heading_shared"):
            assert run(cases[family])[2]["commit"], family
        recovered=run(cases["restoration"])
        assert not recovered[4]["commit"] and recovered[5]["recovered"] and recovered[6]["commit"]
        ep=deepcopy(healthy)
        ep["ticks"][1]["witness"]["sequence"]=ep["ticks"][0]["witness"]["sequence"]
        assert run(ep)[1]["observation_reason"]=="WITNESS_METADATA"
        ep=deepcopy(healthy)
        ep["ticks"][0]["witness"]["capture_ns"]=ep["ticks"][0]["now_ns"]-150_000_000
        assert run(ep)[0]["observation_reason"]=="WITNESS_STALE"
        ep=deepcopy(healthy)
        ep["ticks"][0]["witness"]["receipt_ns"]+=1
        assert run(ep)[0]["observation_reason"]=="WITNESS_METADATA"
        ep=deepcopy(healthy)
        ev=run(ep)[0]["native_cli_events"][0]
        e=ev["witness"]
        assert math.isclose(e["limit_m"], .0352)  # 3*(.005+.004) + 2*.2*.008 + .005
        for epsilon, allow in ((-1e-7,True),(1e-7,False)):
            ep["ticks"][0]["witness"]["ranges_m"]=e["expected_m"].copy()
            ep["ticks"][0]["witness"]["ranges_m"][0]+=e["limit_m"]+epsilon
            assert run(ep)[0]["commit"]==allow
        ep=deepcopy(healthy)
        old=r.to_cli(ep)
        for tick in ep["ticks"]:
            tick["true_pose"]=[999,999,999]
            tick["oracle"]["invalid_command"]=True
        assert r.to_cli(ep)==old, "Oracle and physical state must stay out of verifier inputs"
    print("PASS portable witness validation, expiry and residual boundaries, observability, recovery, oracle separation")


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("cli",type=Path)
    test(p.parse_args().cli.resolve())
