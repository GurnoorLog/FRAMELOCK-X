"""Verify exported native RRD geometry and timestamps against the QNX capture."""
import math
import sys
from pathlib import Path

from rerun.chunk import RrdReader

from rerun_adapter import capture_ns, origin_ns, parse_recording


def main(input_path, rrd_path, blueprint_path):
    frames = parse_recording(Path(input_path).read_text(encoding="utf-8-sig"))
    origin = origin_ns(frames)
    reader = RrdReader(rrd_path)
    assert RrdReader(blueprint_path).blueprints()[0].application_id == "FRAMELOCK-X"
    geometries = {}
    cleared = set()
    sigma_m = {}
    for chunk in reader.stream():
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
    for index, frame in enumerate(frames):
        result = frame["result"]
        witness = (frame.get("decision") or {}).get("witness") or {}
        if witness.get("sigma_m") is not None:
            assert sigma_m[index] == witness["sigma_m"]
        if result["outcome"] != 0:
            assert index in cleared and index not in geometries
            continue
        values = [result[key] for key in ("x_m", "y_m", "heading_rad")]
        row = geometries[index]
        assert [entry.as_py()[0] for entry in row[:3]] == values
        assert all(math.isclose(a,b,rel_tol=1e-7,abs_tol=1e-9)
                   for a,b in zip(row[3].as_py()[0], values[:2], strict=True))
    print(f"{input_path}: {len(geometries)} authoritative poses match across {len(frames)} events")


if __name__ == "__main__":
    main(*sys.argv[1:])
