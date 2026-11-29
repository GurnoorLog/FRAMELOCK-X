"""Read-only conversion of native workbench frames to Rerun recordings."""

import argparse
import json
import math
from pathlib import Path
from uuid import uuid4
from collections import deque

import numpy as np
import rerun as rr
import rerun.blueprint as rrb
from rerun.blueprint.encodings import TextLogColumn, TimelineColumn

APPLICATION = "FRAMELOCK-X"
EVENT = "QNX event"
TIME = "QNX elapsed"
SOURCES = ("Encoder", "Optical", "Registration reference")
COLORS = ([110,171,238], [199,167,255], [240,189,113])
COMMITTED = [101,223,169]
REJECTED = [247,145,118]
WITNESS = [187,166,241]
PAIR_SPECS = ((0,1,"ab_m","Encoder - optical",COLORS[1]),
              (0,2,"ac_m","Encoder - reference",COLORS[2]),
              (1,2,"bc_m","Optical - reference",[123,200,207]))


def blueprint(rows=(), compact=False, *, live=False):
    clock = EVENT if live or any(capture_ns(row) is None for row in rows) else TIME
    xy = [(0,0),(.04,.04)]
    if not live:
        first_fault = next((i for i,row in enumerate(rows) if row["action"]=="fault"),None)
        if first_fault is not None:
            rows = rows[:first_fault+1]
    for frame in rows:
        result = frame["result"]
        witness = (frame.get("decision") or {}).get("witness") or {}
        samples = [frame.get("planned"), *[o.get("world") for o in frame["observations"] if isinstance(o,dict)],
                   *(witness.get("landmarks_m") or [])]
        if result.get("outcome")==0:
            samples.append([result.get("x_m"),result.get("y_m")])
        xy.extend(point[:2] for point in samples if vector(point,2) or vector(point,3))

    def padded(axis, minimum_span):
        low,high = min(axis),max(axis)
        center = (low+high)/2
        radius = max(minimum_span/2,(high-low)*.66)
        return [center-radius,center+radius]

    x,y = zip(*xy,strict=True)
    bounds = rrb.VisualBounds2D(x_range=padded(x,.20), y_range=padded(y,.14))
    residuals = rrb.TimeSeriesView(name="Residuals and limits · m", origin="/residuals",
                                   plot_legend=rrb.PlotLegend(visible=False))
    events = rrb.TextLogView(name="QNX events", origin="/events", contents="/events/milestones",
        columns=rrb.TextLogColumns(timeline_columns=[TimelineColumn(TIME),TimelineColumn(EVENT)],
            text_log_columns=[TextLogColumn("EntityPath",visible=False),TextLogColumn("LogLevel",visible=False),
                              TextLogColumn("Body")]))
    raw = rrb.TextDocumentView(name="Raw frame", origin="/diagnostics/raw_frame")
    decision = rrb.TextDocumentView(name="QNX decision", origin="/diagnostics/decision")
    lower = rrb.Tabs(residuals,events,raw,decision) if compact else rrb.Horizontal(
        residuals,rrb.Tabs(events,decision,raw),column_shares=[9,11])
    return rrb.Blueprint(
        rrb.Vertical(
            rrb.Spatial2DView(name="World XY · metres", origin="/world", visual_bounds=bounds),
            lower,
            row_shares=[13,7],
        ),
        rrb.BlueprintPanel(state="collapsed" if compact else "expanded"),
        rrb.SelectionPanel(state="collapsed" if compact else "expanded"),
        rrb.TimePanel(state="expanded",timeline=clock,play_state="paused"),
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


def authority_pose(result):
    return [result.get(key) for key in ("x_m","y_m","heading_rad")] if result.get("outcome")==0 else None


def command_identity(result):
    return tuple(result.get(key) for key in ("last_epoch","last_session","last_command"))


def trajectory_step(points, frame, previous):
    result = frame["result"]
    pose = authority_pose(result)
    gap = not vector(pose,3)
    if gap:
        if points and points[-1] is not None:
            points.append(None)
        return
    if previous and (frame["action"] in ("restart","reconcile") or result.get("instance")!=previous.get("instance")):
        if points and points[-1] is not None:
            points.append(None)
    if not points or points[-1] is None or (result.get("allow") and command_identity(result)!=command_identity(previous or {})):
        points.append(pose[:2])


def event_label(frame, finished_epoch):
    result = frame["result"]
    action = frame["action"]
    assessment = frame.get("decision") or {}
    reason = result.get("reason","Unknown")
    outcome = result.get("outcome")
    if outcome==2:
        return "Unknown reply",REJECTED
    if outcome==1:
        return "Safety unavailable",REJECTED
    if action=="restart" or action=="reconcile":
        last = result.get("last_command")
        return ("Restart reconciled" if action=="restart" and last else
                "Safety restarted" if action=="restart" else "Authority reconciled"),COMMITTED
    if reason=="RECOVERED" and action in ("finish","recovery-finish"):
        return "Explicit finish accepted",COMMITTED
    if action in ("begin","recovery-begin") and result.get("state")=="REVALIDATING":
        return "Revalidation started",COLORS[0]
    if action=="recovery-collect" and result.get("recovery")==2:
        return "Two qualifying evidence sets",COLORS[0]
    if result.get("allow"):
        follows_finish = finished_epoch==(result.get("instance"),result.get("epoch"))
        return ("New motion committed" if follows_finish else "Healthy motion committed"),COMMITTED
    if action=="fault":
        return "Optical registration shift",REJECTED
    if assessment.get("reason")=="WITNESS_DISAGREEMENT":
        return "Witness disagreement",WITNESS
    if result.get("command") and not result.get("allow"):
        return "Proposal rejected",REJECTED
    return action.replace("-"," ").capitalize(),[199,204,212]


def point(rec, path, value, color, caption, fields, show_label=False, radius=4):
    if not vector(value,3):
        rec.log(path,rr.Clear(recursive=True))
        return
    rec.log(path,rr.Points2D([value[:2]],colors=color,radii=rr.Radius.ui_points(radius),
                             labels=[caption],show_labels=show_label),
            rr.AnyValues(x_m=value[0],y_m=value[1],heading_rad=value[2],**fields))


def log_frame(rec, frame, index, zero, points, finished_epoch):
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
    known_pose = authority_pose(result)
    anchors = witness.get("landmarks_m")
    surveyed = isinstance(anchors,list) and len(anchors)==3 and all(vector(a,2) for a in anchors)
    identity = metadata(result,("instance","epoch","session","command","command_epoch","last_epoch",
                                "last_session","last_command","outcome","reason","state"))
    point(rec,"world/committed",known_pose,COMMITTED,"Committed pose",identity,show_label=True,radius=5)
    segments, run = [], []
    for point_in_history in points:
        if point_in_history is None:
            if len(run)>1:
                segments.append(run)
            run = []
        else:
            run.append(point_in_history)
    if len(run)>1:
        segments.append(run)
    if segments:
        rec.log("world/trajectory",rr.LineStrips2D(segments,colors=[*COMMITTED,170],draw_order=-1),
                rr.AnyValues(description="Confirmed QNX positions. Lines connect recorded commits; gaps separate uncertain intervals."))
    else:
        rec.log("world/trajectory",rr.Clear(recursive=True))
    if vector(known_pose,3):
        heading = known_pose[2]
        rec.log("world/heading",rr.Arrows2D(origins=[known_pose[:2]],
                vectors=[[.012*math.cos(heading),.012*math.sin(heading)]],colors=COMMITTED))
    else:
        rec.log("world/heading",rr.Clear(recursive=True))
    proposal = frame.get("planned")
    rejected = outcome==0 and not result.get("allow") and vector(proposal,3)
    disposition = {1:"Unavailable",2:"Unknown reply"}.get(outcome,"Committed proposal" if result.get("allow") else "Rejected proposal")
    point(rec,"world/proposal",None if rejected else proposal,[242,208,135],disposition,identity)
    point(rec,"world/rejected",proposal if rejected else None,REJECTED,"Rejected proposal",identity,radius=6)

    obs = {row.get("source"):row for row in frame["observations"]
           if isinstance(row,dict) and type(row.get("source")) is int}
    limits = {**(frame.get("derived_limits") or {}),"ab_m":assessment.get("ab_limit_m")}
    for source,name in enumerate(SOURCES):
        row = obs.get(source,{})
        fields = metadata(row,("capture_ns","age_ms","sigma_m","sigma_rad","valid"))
        world = row.get("world")
        separated = vector(world,3) and (not vector(known_pose,3) or math.dist(world[:2],known_pose[:2])>=.08)
        point(rec,"world/observation/"+str(source),world,COLORS[source],name,
              {"source_name":name,**fields},show_label=source==1 and separated and not surveyed)

    disagreement, colors, pairs = [], [], []
    for left,right,key,name,color in PAIR_SPECS:
        value, limit = assessment.get(key), limits.get(key)
        a,b = obs.get(left,{}),obs.get(right,{})
        if (number(value) and number(limit) and value>limit and a.get("valid") and b.get("valid")
                and vector(a.get("world"),3) and vector(b.get("world"),3)):
            disagreement.append([a["world"][:2],b["world"][:2]])
            colors.append([*color,150])
            pairs.append(f"{name} · {value:.4f} m / {limit:.4f} m")
    if disagreement:
        rec.log("world/disagreement",rr.LineStrips2D(disagreement,colors=colors,draw_order=-2),
                rr.AnyValues(pairs=pairs))
    else:
        rec.log("world/disagreement",rr.Clear(recursive=True))

    if surveyed:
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
    if witness.get("reason")=="WITNESS_DISAGREEMENT" and surveyed and vector(measured,3):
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
    label, event_color = event_label(frame,finished_epoch)
    registration = frame.get("registration")
    coordinates = (", ".join(f"{value:.9g}" for value in known_pose) if vector(known_pose,3) else "Unknown")
    decision = {
        "event":label, "state":phase, "verifier_reason":assessment.get("reason"),
        "transaction_reason":result.get("reason"),
        "committed_x_m, y_m, heading_rad":coordinates,
        "qualifying_sets":result.get("recovery"),
        "registration_x_m, y_m, heading_rad":registration,
        "witness_state":witness.get("reason"), "witness_sigma_m":witness.get("sigma_m"),
        **{key:value for key,value in identity.items() if key not in ("state","reason")},
    }
    evidence = {key:value for key,value in decision.items() if value is not None}
    rec.log("diagnostics/decision",rr.TextDocument("\n".join(f"{key}: {value}" for key,value in evidence.items())),
            rr.AnyValues(**{key:str(value) for key,value in evidence.items() if "," not in key}))
    rec.log("diagnostics/raw_frame",rr.TextDocument(json.dumps(frame,indent=2,ensure_ascii=False)))
    rec.log("events/decision",rr.TextLog(f"{label} · {phase} · {reason}"),
            rr.AnyValues(**identity,capture_ns=str(stamp) if stamp is not None else "unknown"))
    # Put the human label first so the native table stays useful at desktop widths.
    suffix = " · proposal rejected" if rejected and label!="Proposal rejected" else ""
    if label=="Explicit finish accepted" and result.get("recovery")==2:
        suffix = " · 2 qualifying sets"
    rec.log("events/milestones",rr.TextLog(f"{label}{suffix} · {reason}",color=event_color),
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


def write_frames(rec, rows, start, zero, static=False, prior=()):
    if static:
        rec.log("world",rr.ViewCoordinates.RIGHT_HAND_Y_UP,static=True)
        has_survey = any(((frame.get("decision") or {}).get("witness") or {}).get("landmarks_m")
                         for frame in rows)
        length = .34 if has_survey else .065
        axes = [[length,0],[0,length]]
        colors = [[170,110,110],[112,158,130]]
        rec.log("world/axes",rr.Arrows2D(origins=[[0,0],[0,0]],vectors=axes,colors=colors,draw_order=-3),
                rr.Points2D(axes,colors=colors,radii=rr.Radius.ui_points(2),labels=["X · m","Y · m"],
                            show_labels=True,draw_order=-2),static=True)
        for _,_,_,name,color in PAIR_SPECS:
            rec.log(["residuals",name],rr.SeriesLines(colors=color,names=name,widths=2),static=True)
            rec.log(["residuals",name+" limit"],rr.SeriesLines(colors=[*color,140],widths=1),static=True)
    points = deque(maxlen=400)
    previous, finished_epoch = None, None
    for index,frame in enumerate((*prior,*rows),start-len(prior)):
        trajectory_step(points,frame,previous)
        if index>=start:
            log_frame(rec,frame,index,zero,points,finished_epoch)
        result = frame["result"]
        if result.get("reason")=="RECOVERED" and result.get("outcome")==0:
            finished_epoch = (result.get("instance"),result.get("epoch"))
        elif result.get("allow") or frame["action"]=="restart":
            finished_epoch = None
        previous = result


def encode(rows, start=0, zero=None, recording_id=None, include_blueprint=True, compact=False, *, prior=(), name=None):
    rec = recording(recording_id or uuid4())
    pipe = rr.binary_stream(recording=rec)
    if include_blueprint:
        rec.send_recording_name(name or ("Live QNX" if recording_id else "Replay QNX"))
        rec.send_blueprint(blueprint(rows,compact=compact,live=recording_id is not None))
    write_frames(rec,rows,start,origin_ns(rows) if zero is None else zero,static=include_blueprint,prior=prior)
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
    parser.add_argument("--demo",action="store_true",help="Start the exported recording at its recorded optical registration fault")
    args = parser.parse_args()
    rows = parse_recording(args.input.read_text(encoding="utf-8-sig"))
    start = 0
    if args.demo:
        start = next((i for i,row in enumerate(rows) if row["action"]=="fault" and
                      row["result"].get("state","").startswith("HOLD") and capture_ns(row) is not None),None)
        if start is None:
            parser.error("The input recording has no timed optical registration fault that held motion")
    layout = blueprint(rows)
    with recording(uuid4()) as rec:
        rec.save(args.recording,default_blueprint=layout)
        rec.send_recording_name("Replay QNX · Optical registration fault" if args.demo else "Replay QNX")
        write_frames(rec,rows[start:],start,origin_ns(rows),static=True,prior=rows[:start])
    layout.save(APPLICATION,args.blueprint)


if __name__=="__main__":
    main()
