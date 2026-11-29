"""Verify exported native RRD geometry and timestamps against the QNX capture."""
import math
import sys
from collections import deque
from pathlib import Path

from rerun.chunk import RrdReader

from rerun_adapter import capture_ns, origin_ns, parse_recording


def main(input_path, rrd_path, blueprint_path, *options):
    frames = parse_recording(Path(input_path).read_text(encoding="utf-8-sig"))
    origin = origin_ns(frames)
    reader = RrdReader(rrd_path)
    assert RrdReader(blueprint_path).blueprints()[0].application_id == "FRAMELOCK-X"
    first = next(i for i,f in enumerate(frames) if f["action"]=="fault") if "--demo" in options else 0
    geometries = {}
    cleared = set()
    sigma_m = {}
    trajectory = {}
    milestones = {}
    for chunk in reader.stream():
        if chunk.entity_path in ("/world/trajectory", "/events/milestones"):
            batch = chunk.to_record_batch()
            column = "LineStrips2D:strips" if chunk.entity_path=="/world/trajectory" else "TextLog:text"
            if column in batch.schema.names:
                target = trajectory if chunk.entity_path=="/world/trajectory" else milestones
                target.update(zip(batch.column("QNX event").to_pylist(),batch.column(column).to_pylist(),strict=True))
        if chunk.entity_path == r"/residuals/Witness\ sigma":
            batch = chunk.to_record_batch()
            sigma_m.update((sequence, value[0]) for sequence,value in zip(
                batch.column("QNX event").to_pylist(),batch.column("Scalars:scalars").to_pylist(),strict=True))
        if chunk.entity_path != "/world/committed":
            continue
        batch = chunk.to_record_batch()
        if "Clear:is_recursive" in batch.schema.names:
            cleared.update(batch.column("QNX event").to_pylist())
        if "Points2D:positions" not in batch.schema.names:
            continue
        for row, sequence in enumerate(batch.column("QNX event").to_pylist()):
            geometries[sequence] = [batch.column(key)[row] for key in
                                    ("x_m", "y_m", "heading_rad", "Points2D:positions")]
            timestamp = capture_ns(frames[sequence])
            if timestamp is not None:
                assert batch.column("QNX elapsed")[row].value == timestamp-origin
    points = deque(maxlen=400)
    previous = {}
    for index, frame in enumerate(frames):
        result = frame["result"]
        confirmed = result["outcome"]==0
        changed_session = previous and result.get("instance")!=previous.get("instance")
        if points and points[-1] is not None and (not confirmed or changed_session or frame["action"] in ("reconcile","restart")):
            points.append(None)
        if confirmed and (not points or points[-1] is None or result["allow"]):
            points.append([result["x_m"],result["y_m"]])
        previous = result
        if index<first:
            assert index not in geometries and index not in milestones
            continue
        segments = [[]]
        for point in points:
            if point is None:
                segments.append([])
            else:
                segments[-1].append(point)
        expected = [segment for segment in segments if len(segment)>1]
        actual = trajectory.get(index,[])
        assert [len(s) for s in actual]==[len(s) for s in expected], (index, actual, expected)
        for observed, reference in zip(actual,expected,strict=True):
            assert all(math.isclose(a,b,rel_tol=1e-7,abs_tol=1e-9)
                       for ap,bp in zip(observed,reference,strict=True) for a,b in zip(ap,bp,strict=True))
        label = milestones[index][0]
        witness = (frame.get("decision") or {}).get("witness") or {}
        if witness.get("sigma_m") is not None:
            assert sigma_m[index] == witness["sigma_m"]
        if result["outcome"] != 0:
            assert index in cleared and index not in geometries
            if result["outcome"]==2:
                assert label.startswith("Unknown reply")
            continue
        values = [result[key] for key in ("x_m", "y_m", "heading_rad")]
        row = geometries[index]
        assert [entry.as_py()[0] for entry in row[:3]] == values
        assert all(math.isclose(a,b,rel_tol=1e-7,abs_tol=1e-9)
                   for a,b in zip(row[3].as_py()[0], values[:2], strict=True))
        if frame["action"]=="fault":
            assert label.startswith("Optical registration shift")
        if result["reason"]=="RECOVERED":
            assert label.startswith("Explicit finish accepted")
        if witness.get("reason")=="WITNESS_DISAGREEMENT":
            assert label.startswith("Witness disagreement")
    print(f"{input_path}: {len(geometries)} poses and trajectory match across {len(frames)-first} events")


if __name__ == "__main__":
    main(*sys.argv[1:])
