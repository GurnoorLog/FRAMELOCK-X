"""Read-only conversion of native workbench frames to Rerun recordings."""

import argparse
import json
import math
from pathlib import Path
from uuid import uuid4

import numpy as np
import rerun as rr
import rerun.blueprint as rrb

APPLICATION = "FRAMELOCK-X"
EVENT = "QNX event"
TIME = "QNX elapsed"
SOURCES = ("Encoder", "Optical", "Registration reference")
COLORS = ([110,171,238], [199,167,255], [240,189,113])


def blueprint(rows=(), compact=False):
    xy = [(0,0),(.05,.05)]
    for frame in rows:
        result = frame["result"]
        witness = (frame.get("decision") or {}).get("witness") or {}
        samples = [frame.get("planned"), *[o.get("world") for o in frame["observations"] if isinstance(o,dict)],
                   *(witness.get("landmarks_m") or [])]
        if result.get("outcome")==0:
            samples.append([result.get("x_m"),result.get("y_m")])
        xy.extend(point[:2] for point in samples if vector(point,2) or vector(point,3))

    def padded(axis):
        low,high = min(axis),max(axis)
        pad = max(.025,(high-low)*.16)
        return [low-pad,high+pad]

    x,y = zip(*xy,strict=True)
    bounds = rrb.VisualBounds2D(x_range=padded(x), y_range=padded(y))
    residuals = rrb.TimeSeriesView(name="Residuals and limits · m", origin="/residuals",
                                   plot_legend=rrb.PlotLegend(visible=False))
    events = rrb.TextLogView(name="QNX events", origin="/events")
    raw = rrb.TextDocumentView(name="Raw frame", origin="/diagnostics/raw_frame")
    decision = rrb.TextDocumentView(name="QNX decision", origin="/diagnostics/decision")
    lower = rrb.Tabs(residuals,events,raw,decision) if compact else rrb.Horizontal(
        residuals,rrb.Tabs(events,raw,decision),column_shares=[5,4])
    return rrb.Blueprint(
        rrb.Vertical(
            rrb.Spatial2DView(name="World XY · metres", origin="/world", visual_bounds=bounds),
            lower,
            row_shares=[7,3],
        ),
        rrb.BlueprintPanel(expanded=not compact),
        rrb.SelectionPanel(expanded=not compact),
        rrb.TimePanel(expanded=True),
        auto_views=False,
    )


def parse_recording(text):
    rows = [json.loads(line) for line in text.splitlines() if line.strip()]
    if not 0 < len(rows) <= 10_000 or any(
        not isinstance(row, dict) or row.get("event") != "workbench_frame"
        or row.get("schema") not in (1,2) or not isinstance(row.get("result"), dict)
        or row["result"].get("env") != "qnx" or not isinstance(row.get("action"), str)
        or not isinstance(row.get("observations"), list) or len(row["observations"]) > 3
        for row in rows
    ):
        raise ValueError("Expected a non-empty FRAMELOCK-X QNX workbench recording")
    return rows


def capture_ns(row):
    value = row.get("time_ns")
    return value if type(value) is int and 0 <= value < 2**63 else None


def origin_ns(rows):
    return next((stamp for row in rows if (stamp:=capture_ns(row)) is not None), None)


def vector(value, dimensions):
    return isinstance(value, (list,tuple)) and len(value)==dimensions and all(
        type(item) in (float,int) and -1000 <= item <= 1000 for item in value)


def number(value):
    return type(value) in (float,int) and -1e12 <= value <= 1e12


def metadata(record, keys):
    return {key: str(record[key]) for key in keys if record.get(key) is not None}


def point(rec, path, value, color, caption, fields, show_label=False):
    if not vector(value,3):
        rec.log(path,rr.Clear(recursive=True))
        return
    rec.log(path,rr.Points2D([value[:2]],colors=color,radii=rr.Radius.ui_points(4),
                             labels=[caption],show_labels=show_label),
            rr.AnyValues(x_m=value[0],y_m=value[1],heading_rad=value[2],**fields))


def log_frame(rec, frame, index, zero):
    rec.reset_time()
    rec.set_time(EVENT,sequence=index)
    stamp = capture_ns(frame)
    if stamp is not None and zero is not None:
        rec.set_time(TIME,duration=np.timedelta64(stamp-zero,"ns"))
    result = frame["result"]
    assessment = frame.get("decision") or {}
    previous = frame.get("motion") or {}
    witness = assessment.get("witness") or {}
    action = frame["action"]
    outcome = result.get("outcome")
    known_pose = [result.get(key) for key in ("x_m","y_m","heading_rad")] if outcome == 0 else None
    identity = metadata(result,("instance","epoch","session","command","command_epoch","last_epoch",
                                "last_session","last_command","outcome","reason","state"))
    point(rec,"world/committed",known_pose,[101,223,169],"Committed pose",identity,show_label=True)
    if vector(known_pose,3):
        heading = known_pose[2]
        rec.log("world/heading",rr.Arrows2D(origins=[known_pose[:2]],
                vectors=[[.012*math.cos(heading),.012*math.sin(heading)]],colors=[101,223,169]))
    else:
        rec.log("world/heading",rr.Clear(recursive=True))
    proposal = frame.get("planned")
    disposition = {1:"Unavailable",2:"Unknown reply"}.get(outcome,"Proposal" if result.get("allow") else "Held proposal")
    point(rec,"world/proposal",proposal,[240,189,113],disposition,identity)

    obs = {row.get("source"):row for row in frame["observations"]
           if isinstance(row,dict) and type(row.get("source")) is int}
    for source,name in enumerate(SOURCES):
        row = obs.get(source,{})
        fields = metadata(row,("capture_ns","age_ms","sigma_m","sigma_rad","valid"))
        world = row.get("world")
        separated = vector(world,3) and (not vector(known_pose,3) or math.dist(world[:2],known_pose[:2])>=.08)
        point(rec,"world/observation/"+str(source),world,COLORS[source],name,
              {"source_name":name,**fields},show_label=source==1 and separated)

    anchors = witness.get("landmarks_m")
    if isinstance(anchors,list) and len(anchors)==3 and all(vector(a,2) for a in anchors):
        rec.log("world/witness",rr.Points2D(anchors,radii=rr.Radius.ui_points(4),
                    colors=[187,166,241],labels=["Landmark 1","Landmark 2","Landmark 3"],show_labels=True),
                rr.AnyValues(**metadata(witness,("reason","seen","age_ns","calibration","sigma_m","limit_m"))))
    else:
        rec.log("world/witness",rr.Clear(recursive=True))

    residuals = {"Encoder - optical": assessment.get("ab_m"),
                 "Encoder - reference": assessment.get("ac_m"),
                 "Optical - reference": assessment.get("bc_m"),
                 "Encoder - optical limit": assessment.get("ab_limit_m"),
                 "Witness limit": witness.get("limit_m"),
                 "Witness sigma": witness.get("sigma_m")}
    residuals.update({"Encoder - reference limit": (frame.get("derived_limits") or {}).get("ac_m"),
                      "Optical - reference limit": (frame.get("derived_limits") or {}).get("bc_m")})
    measured,expected = witness.get("measured_m"),witness.get("expected_m")
    if (witness.get("reason")=="WITNESS_DISAGREEMENT" and isinstance(anchors,list)
            and len(anchors)==3 and all(vector(a,2) for a in anchors) and vector(measured,3)):
        angles = np.linspace(0,2*np.pi,101)
        directions = np.column_stack((np.cos(angles),np.sin(angles)))
        rings = [np.asarray(anchor)+radius*directions for anchor,radius in zip(anchors,measured,strict=True)]
        rec.log("world/witness_ranges",rr.LineStrips2D(rings,colors=[187,166,241,124]),
                rr.AnyValues(measured_m=measured,expected_m=expected))
    else:
        rec.log("world/witness_ranges",rr.Clear(recursive=True))
    if vector(measured,3) and vector(expected,3):
        residuals.update({f"Witness landmark {i+1}": abs(m-e)
                          for i,(m,e) in enumerate(zip(measured,expected,strict=True))})
    for name,value in residuals.items():
        if number(value):
            rec.log(["residuals",name],rr.Scalars(value))

    phase = "Unknown reply" if outcome == 2 else "Unavailable" if outcome == 1 else result.get("state","Unknown")
    reason = assessment.get("reason") or result.get("reason","Unknown")
    if action in ("begin","finish","recovery-begin","recovery-collect","recovery-finish","reconcile"):
        reason = result.get("reason",reason)
    label = {"healthy":"Healthy step", "fault":"Optical registration shift",
             "shared":"Shared primary offset", "recovery-begin":"Begin revalidation",
             "recovery-collect":"Collect qualifying sets", "recovery-finish":"Request finish",
             "reconcile":"Authoritative status reconciled"}.get(action,action)
    registration = frame.get("registration")
    coordinates = (", ".join(f"{value:.9g}" for value in known_pose) if vector(known_pose,3) else "Unknown")
    decision = {
        **identity, "action":label, "state":phase, "observation_reason":assessment.get("reason"),
        "committed_x_m, y_m, heading_rad":coordinates,
        "qualifying_sets":result.get("recovery"),
        "registration_x_m, y_m, heading_rad":registration,
        "witness_state":witness.get("reason"), "witness_sigma_m":witness.get("sigma_m"),
    }
    evidence = {key:value for key,value in decision.items() if value is not None}
    rec.log("diagnostics/decision",rr.TextDocument("\n".join(f"{key}: {value}" for key,value in evidence.items())),
            rr.AnyValues(**{key:str(value) for key,value in evidence.items() if "," not in key}))
    rec.log("diagnostics/raw_frame",rr.TextDocument(json.dumps(frame,indent=2,ensure_ascii=False)))
    rec.log("events/decision",rr.TextLog(f"{label} · {phase} · {reason}"),
            rr.AnyValues(**identity,capture_ns=str(stamp) if stamp is not None else "unknown"))
    rec.log("events/state",rr.StateChange(state=phase))
    for detail in frame.get("events") or ():
        if isinstance(detail,dict) and detail.get("event") in ("begin","finish","authorization","registration"):
            fields = metadata(detail,("now_ns","epoch","command","commit_ns","state","reason"))
            rec.log("events/native",rr.TextLog(f"{detail['event']} · {detail.get('reason','—')}"),
                    *([rr.AnyValues(**fields)] if fields else []))
    if result.get("command") or outcome in (1,2) or action=="restart":
        rec.log("events/transaction",rr.TextLog(f"{disposition} · {action} · last commit {result.get('last_command') or '—'}"),
                rr.AnyValues(**identity,**metadata(previous,("check_ns","dx_m","dy_m","dtheta_rad"))))


def recording(recording_id):
    rec = rr.RecordingStream(APPLICATION,recording_id=recording_id)
    rec.set_log_time_enabled(False)
    return rec


def write_frames(rec, rows, start, zero, static=False):
    if static:
        rec.log("world",rr.ViewCoordinates.RIGHT_HAND_Y_UP,static=True)
        rec.log("world/axes",rr.Arrows2D(origins=[[0,0],[0,0]],vectors=[[.04,0],[0,.04]],
                colors=[[143,104,104],[103,142,122]],labels=["X","Y"],show_labels=True),static=True)
    for index,frame in enumerate(rows,start):
        log_frame(rec,frame,index,zero)


def encode(rows, start=0, zero=None, recording_id=None, include_blueprint=True, compact=False):
    rec = recording(recording_id or uuid4())
    pipe = rr.binary_stream(recording=rec)
    if include_blueprint:
        rec.send_recording_name("Live QNX" if recording_id else "Replay · recorded QNX data")
        rec.send_blueprint(blueprint(rows,compact=compact))
    write_frames(rec,rows,start,origin_ns(rows) if zero is None else zero,static=include_blueprint)
    result = pipe.read()
    rec.disconnect()
    if not result:
        raise RuntimeError("Rerun did not produce recording data")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input",type=Path)
    parser.add_argument("recording",type=Path)
    parser.add_argument("blueprint",type=Path)
    args = parser.parse_args()
    rows = parse_recording(args.input.read_text(encoding="utf-8-sig"))
    layout = blueprint(rows)
    with recording(uuid4()) as rec:
        rec.save(args.recording,default_blueprint=layout)
        write_frames(rec,rows,0,origin_ns(rows),static=True)
    layout.save(APPLICATION,args.blueprint)


if __name__=="__main__":
    main()
