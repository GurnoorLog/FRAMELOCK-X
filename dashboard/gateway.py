"""Local-only dashboard gateway for the authorized, isolated QNX simulator."""
import argparse
from collections import deque
import csv
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import math
from pathlib import Path
import re
import secrets
import shlex
import subprocess
from threading import Lock
import tomllib
from uuid import uuid4

ROOT = Path(__file__).resolve().parents[1]
WEB = ROOT / "dashboard/web"
NATIVE = ROOT / "dashboard/viewer"
VIEWER = ROOT / "build/real-viewer/web"
CONFIG = tomllib.loads((ROOT / "core/verifier.defaults.toml").read_text())
FILES = ("workbench_sensor", "framelock_motion_sim", "framelock_safety", "framelock_ctl")
ACTIONS = {
    "healthy": "./framelock_ctl healthy",
    "fault": "./framelock_ctl fault",
    "ambiguous": "./framelock_ctl ambiguous",
    "missing": "./framelock_ctl missing",
    "stale": ": > workbench.stale && ./framelock_ctl healthy",
    "encoder": ": > workbench.encoder && ./framelock_ctl healthy",
    "reference": ": > workbench.reference && ./framelock_ctl healthy",
    "expired": "./framelock_ctl expired",
    "begin": "./framelock_ctl begin",
    "finish": "./framelock_ctl finish",
    **{name: f"./framelock_ctl {name}" for name in (
        "shared", "witness-bad", "witness-correlated", "witness-stale", "witness-lost", "witness-cal",
        "recovery-begin", "recovery-sample", "recovery-collect", "recovery-finish")},
    "restart": (
        'kill -KILL "$(cat safety.pid)" && '
        'while kill -0 "$(cat safety.pid)" 2>/dev/null; do sleep 0.1; done; '
        './framelock_safety "$(cat sensor.pid)" "$(cat motion.pid)" >> safety.log 2>&1 </dev/null '
        '& echo $! > safety.pid; wait_ready'
    ),
}
READY = 'wait_ready() { i=0; until ./framelock_ctl safety 2>/dev/null; do i=$((i+1)); [ "$i" -lt 15 ] || return 1; sleep 0.1; done; }; '
GUIDED_EPOCH = ("recovery-begin", "recovery-collect", "recovery-finish")
MIN_GUEST_FREE_KIB = 16_384


def run(command):
    result = subprocess.run(command, text=True, encoding="utf-8", capture_output=True, timeout=12)
    if result.returncode:
        raise RuntimeError(result.stderr.strip() or f"Guest command exited {result.returncode}")
    return result.stdout


def rows(output):
    return [json.loads(line) for line in output.splitlines() if line.startswith("{")]


def pose(event):
    return [event[key] for key in ("x_m", "y_m", "heading_rad")]


class Guest:
    def __init__(self, key, port, session):
        self.target = "qnxuser@127.0.0.1"
        self.session = session
        self.options = [
            "-i", str(key), "-o", "IdentitiesOnly=yes", "-o", "BatchMode=yes",
            "-o", "StrictHostKeyChecking=yes", "-o", "ConnectTimeout=3",
            "-o", f"UserKnownHostsFile={ROOT / 'build/recovery/qnx-known-hosts'}",
            "-c", "aes128-ctr", "-o", "MACs=hmac-sha2-256",
        ]
        self.port = str(port)

    def ssh(self, command):
        return run(["ssh", *self.options, "-p", self.port, self.target, command])

    def storage_preflight(self, minimum):
        output = self.ssh('set -e; uname -a; df -k "$HOME"')
        if not re.match(r"QNX .+ 8\.0\.\d+ .+ x86_64",output):
            raise RuntimeError("Expected the authorized QNX 8.0 x86-64 VM")
        volumes = [line.split() for line in output.splitlines() if re.match(r"^\s*/dev/",line)]
        if len(volumes)!=1 or len(volumes[0])<6 or not volumes[0][3].isdigit():
            raise RuntimeError("Could not determine free space on the QNX session filesystem")
        free = int(volumes[0][3])
        if free<minimum:
            raise RuntimeError(f"Insufficient QNX storage: {free} KiB free, {minimum} KiB required. Preserve logs before clearing identified test files.")
        print(f"QNX storage preflight PASS: {free} KiB free ({minimum} KiB required)")

    def prepare(self, directory, witness=None):
        lines = self.ssh('set -e; uname -a; umask 077; mktemp -d "$HOME/framelock-workbench.XXXXXXXX"').splitlines()
        if len(lines) != 2 or not re.fullmatch(r"QNX .+ 8\.0\.\d+ .+ x86_64", lines[0]):
            raise RuntimeError("Expected the authorized QNX 8.0 x86-64 VM")
        remote = self.checked_path(lines[1])
        files = [directory / name for name in FILES]
        run(["scp", *self.options, "-P", self.port, *(str(path) for path in files), f"{self.target}:{remote}/"])
        verify = "".join(
            f'case "$(openssl dgst -sha256 {path.name})" in *{hashlib.sha256(path.read_bytes()).hexdigest()}) '
            ';; *) exit 2;; esac; ' for path in files
        )
        if witness not in (None, "1", "degenerate"):
            raise ValueError("Invalid witness configuration")
        mode = f"export FRAMELOCK_WITNESS={witness}; " if witness else ""
        self.ssh(
            f"set -e; cd {shlex.quote(remote)}; {verify}chmod u+x {' '.join(FILES)}; "
            + mode +
            "./workbench_sensor 731 0 > sensor.log 2>&1 </dev/null & echo $! > sensor.pid; "
            './framelock_motion_sim "$(cat sensor.pid)" > motion.log 2>&1 </dev/null & echo $! > motion.pid; '
            './framelock_safety "$(cat sensor.pid)" "$(cat motion.pid)" > safety.log 2>&1 </dev/null & echo $! > safety.pid; '
            + READY + "wait_ready"
        )
        self.session.parent.mkdir(parents=True, exist_ok=True)
        self.session.write_text(remote, encoding="ascii")
        print(f"{lines[0]} | verified {len(files)}/{len(files)} files | {remote}")

    @staticmethod
    def checked_path(value):
        if not re.fullmatch(r"/[\w./-]+/framelock-workbench\.[A-Za-z0-9]+", value):
            raise RuntimeError("Invalid workbench guest directory")
        return value

    def call(self, command):
        if not self.session.is_file():
            raise RuntimeError("Create a guest session with --prepare to enable live mode.")
        remote = self.checked_path(self.session.read_text(encoding="ascii").strip())
        return self.ssh(f"cd {shlex.quote(remote)} || exit 2; {command}")

    def action(self, name, epoch=None):
        command = ACTIONS[name]
        if epoch is not None:
            if name not in (*GUIDED_EPOCH, "healthy") or not isinstance(epoch, int) or not 0 < epoch < 2**64:
                raise ValueError("Invalid explicit workflow epoch")
            command = f"./framelock_ctl --epoch {epoch} {name}"
        return rows(self.call(self.capture(command)))

    @staticmethod
    def capture(command):
        return (
            's=$(wc -l < sensor.log); v=$(wc -l < safety.log); m=$(wc -l < motion.log); '
            + READY + command + '; rc=$?; '
            'for file in "sensor:$s" "safety:$v" "motion:$m"; do '
            r'n=${file#*:}; sed -n "$((n+1)),\$p" "${file%:*}.log"; done; exit $rc')

    def registration(self, epoch):
        entries = rows(self.call("""grep '"event":"registration"' sensor.log | tail -n 1"""))
        if entries and entries[0].get("epoch") == epoch:
            return [entries[0][key] for key in ("x", "y", "heading")]
        return [0, 0, 0]

    def status(self):
        output = self.call('./framelock_ctl safety && if [ -r safety.witness ] && read mode < safety.witness; '
                           'then printf "witness=%s\\n" "$mode"; fi')
        events = rows(output)
        if len(events) != 1 or events[0].get("event") != "cli":
            raise RuntimeError("No authoritative status received")
        mode = re.search(r"^witness=([012])$", output, re.MULTILINE)
        if mode:
            events[0]["witness_required"] = mode[1] != "0"
        return events[0]


def make_frame(events, action, registration, previous):
    cli = next(event for event in events if event.get("event") == "cli")
    capture = next((event for event in reversed(events) if event.get("event") == "capture"), {})
    captures = [source["capture_ns"] for source in capture.get("observations", [])]
    observed = next((event for event in reversed(events) if event.get("event") == "observations"
                     and captures and min(captures) <= event["now_ns"] <= capture["received_ns"]), {})
    motion = next((event for event in reversed(events) if event.get("event") == "motion"), {})
    for event in events:
        if event.get("event") == "registration":
            registration = [event[key] for key in ("x", "y", "heading")]
    if action == "restart":
        registration = [0, 0, 0]
    observations = capture.get("observations", [])
    for source in observations:
        x, y, heading = source["pose"]
        if None in (x, y, heading):
            source["world"] = None
        elif source["source"] == 1:
            tx, ty, a = registration
            source["world"] = [tx + math.cos(a)*x - math.sin(a)*y,
                               ty + math.sin(a)*x + math.cos(a)*y, heading+a]
        else:
            source["world"] = source["pose"]
        if observed.get("now_ns") and source["capture_ns"] <= observed["now_ns"]:
            source["age_ms"] = (observed["now_ns"] - source["capture_ns"])/1e6
    limits = {}
    if "ab_limit_m" in observed and len(observations) == 3 and all("age_ms" in item for item in observations):
        radii = {item["source"]: CONFIG["sigma_multiplier"] * item["sigma_m"] +
                 CONFIG["max_speed_m_s"] * item["age_ms"] / 1000 for item in observations}
        margin = CONFIG["position_margin_m"]
        if math.isclose(radii[0] + radii[1] + margin, observed["ab_limit_m"], abs_tol=1e-9):
            limits = {"ac_m": radii[0] + radii[2] + margin, "bc_m": radii[1] + radii[2] + margin}
    candidate = None
    if motion.get("command") and previous and "dx_m" in motion and cli.get("outcome") != 1:
        x, y, a = previous
        dx, dy = motion["dx_m"], motion["dy_m"]
        candidate = [x + math.cos(a)*dx - math.sin(a)*dy,
                     y + math.sin(a)*dx + math.cos(a)*dy, a + motion["dtheta_rad"]]
    stamp = (observed.get("now_ns") or motion.get("check_ns") or
             next((e["now_ns"] for e in reversed(events) if e.get("now_ns")), None))
    return {
        "event": "workbench_frame", "schema": 2 if observed.get("witness") else 1,
        "action": action, "time_ns": stamp,
        "result": cli, "decision": observed, "motion": motion, "observations": observations,
        "registration": registration, "planned": candidate, "events": events, "derived_limits": limits,
    }


def experiments():
    frozen = ROOT / "evidence/prompt3"
    result_path = frozen / "results.csv"
    manifest = json.loads((frozen / "manifest.json").read_text(encoding="utf-8"))
    if hashlib.sha256(result_path.read_bytes()).hexdigest() != manifest["outputs"]["results.csv"]:
        raise RuntimeError("Frozen experiment CSV does not match its manifest")
    with result_path.open(newline="", encoding="utf-8") as file:
        return [{key: int(row[key]) for key in ("attempts", "tp", "tn", "invalid", "unsafe", "valid",
                 "valid_blocked", "fault_episodes", "detected_episodes", "correct_attribution",
                 "identifiable", "ambiguity_correct", "ambiguous_expected")} |
                {"family": row["family"], "arm": row["arm"], "seed": int(row["seed"])}
                for row in csv.DictReader(file) if row["split"] == "holdout"]


def witness_experiments():
    path = ROOT / "evidence/witness-v1/episodes.csv"
    if not path.is_file():
        return []
    with path.open(newline="", encoding="utf-8") as file:
        return [{key: value if key in ("episode","arm","family") else int(value)
                 for key,value in row.items() if key != "delay_ticks"} for row in csv.DictReader(file)]


class Workbench:
    def __init__(self, guest):
        self.guest = guest
        self.frames = deque(maxlen=400)
        self.frame_sequence = 0
        self.first_capture_ns = None
        self.lock = Lock()
        self.token = secrets.token_urlsafe(24)
        self.registration = None
        self.reconcile_pending = False

    def append_frame(self, frame):
        self.frames.append(frame)
        self.frame_sequence += 1
        if self.first_capture_ns is None and type(frame.get("time_ns")) is int:
            self.first_capture_ns = frame["time_ns"]

    def live(self, action=None, epoch=None):
        with self.lock:
            submitted = False
            try:
                if action is not None:
                    before = None if action == "restart" else self.guest.status()
                    if self.registration is None and before:
                        self.registration = self.guest.registration(before["epoch"])
                    previous = pose(before) if before else None
                    submitted = True
                    frame = make_frame(self.guest.action(action, epoch), action, self.registration or [0, 0, 0], previous)
                    self.registration = frame["registration"]
                    self.append_frame(frame)
                    if frame["result"].get("outcome") == 2:
                        self.reconcile_pending = True
                        return self.snapshot(False, None, "Transaction outcome unresolved. Read the authority to reconcile.")
                status = self.guest.status()
                if self.reconcile_pending and status.get("outcome")==0:
                    self.append_frame(make_frame([status], "reconcile", self.registration or [0,0,0], None))
                message = ("Authoritative pose and last committed identity refreshed."
                           if self.reconcile_pending else "")
                self.reconcile_pending = False
                return self.snapshot(True, status, message)
            except (OSError, RuntimeError, ValueError, subprocess.TimeoutExpired, StopIteration) as error:
                self.reconcile_pending |= submitted
                message = ("Transaction outcome unresolved. Waiting for authoritative status."
                           if self.reconcile_pending else str(error)[:220])
                return self.snapshot(False, None, message)

    def snapshot(self, connected, status, message):
        return {"connected": connected, "status": status, "message": message,
                "authority_epoch": str(status["epoch"]) if status is not None else None,
                "session": self.guest.session.read_text(encoding="ascii").strip().split("/")[-1]
                if self.guest.session.is_file() else None, "frames": list(self.frames),
                "frame_sequence": self.frame_sequence}


def serve(app, port, native_viewer=True, demo_rrd=None):
    if native_viewer:
        from rerun_adapter import encode, parse_recording
        if not (VIEWER/"viewer.js").is_file():
            raise RuntimeError("Run npm ci and npm run build in dashboard/viewer first.")
        live_id = uuid4()

    class Handler(BaseHTTPRequestHandler):
        def valid_host(self):
            return self.headers.get("Host") == f"127.0.0.1:{port}"

        def send(self, value, mime="application/json", headers=None):
            body = value if isinstance(value, bytes) else json.dumps(value, allow_nan=False).encode()
            self.send_response(200)
            self.send_header("Content-Type", mime)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", (headers or {}).get("Cache-Control", "no-store"))
            self.send_header("X-Content-Type-Options", "nosniff")
            policy = "default-src 'self'; style-src 'self' 'unsafe-inline'"
            if native_viewer:
                policy += "; script-src 'self' 'wasm-unsafe-eval'; img-src 'self' data: blob:; worker-src 'self' blob:"
            self.send_header("Content-Security-Policy", policy)
            for key,value in (headers or {}).items():
                if key != "Cache-Control":
                    self.send_header(key,str(value))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if not self.valid_host():
                return self.send_error(403)
            assets = {"/legacy/": (WEB/"index.html", "text/html; charset=utf-8"),
                      "/legacy/app.js": (WEB/"app.js", "text/javascript; charset=utf-8"),
                      "/legacy/style.css": (WEB/"style.css", "text/css; charset=utf-8"),
                      "/": (NATIVE/"index.html", "text/html; charset=utf-8"),
                      "/viewer.css": (NATIVE/"viewer.css", "text/css; charset=utf-8")}
            try:
                if self.path == "/legacy" or self.path == "/" and not native_viewer:
                    self.send_response(302)
                    self.send_header("Location", "/legacy/")
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                elif self.path == "/favicon.ico":
                    self.send_response(204)
                    self.end_headers()
                elif self.path == "/?demo=1" and native_viewer and demo_rrd:
                    self.send((NATIVE/"index.html").read_bytes(), "text/html; charset=utf-8")
                elif self.path == "/demo.rrd" and native_viewer and demo_rrd:
                    self.send(demo_rrd.read_bytes(),"application/octet-stream")
                elif self.path in assets:
                    path, mime = assets[self.path]
                    self.send(path.read_bytes(), mime)
                elif self.path == "/api/config":
                    self.send({"token": app.token, "rerun": native_viewer})
                elif native_viewer and self.path.startswith("/viewer-assets/"):
                    name = self.path.removeprefix("/viewer-assets/")
                    if not re.fullmatch(r"(?:assets/)?[\w.-]+\.(?:js|wasm|css)",name) or ".." in name:
                        return self.send_error(404)
                    mime = {".js":"text/javascript; charset=utf-8",".wasm":"application/wasm",".css":"text/css"}
                    path = VIEWER/name
                    if not path.is_file():
                        return self.send_error(404)
                    headers = {"Cache-Control":"public, max-age=31536000, immutable"} if name.startswith("assets/") else {}
                    compressed = path.with_suffix(".wasm.gz")
                    if path.suffix == ".wasm":
                        headers["Vary"] = "Accept-Encoding"
                        headers["rerun-final-length"] = path.stat().st_size
                        gzip = re.search(r"(?:^|,)\s*gzip\s*(?:;\s*q=(?!0(?:\.0*)?\s*(?:,|$))[\d.]+)?\s*(?:,|$)",
                                         self.headers.get("Accept-Encoding", ""), re.IGNORECASE)
                        if gzip and compressed.is_file():
                            headers["Content-Encoding"] = "gzip"
                            return self.send(compressed.read_bytes(),mime[path.suffix],headers)
                    self.send(path.read_bytes(),mime[path.suffix],headers)
                elif native_viewer and (match:=re.fullmatch(r"/api/rerun/live\.rrd\?after=(-1|[0-9]{1,16})(&compact=1)?",self.path)):
                    if self.headers.get("X-Workbench-Token") != app.token:
                        return self.send_error(403)
                    after = int(match[1])
                    with app.lock:
                        sequence = app.frame_sequence
                        first = sequence-len(app.frames)
                        start = max(first,after)
                        retained = list(app.frames)
                        zero = app.first_capture_ns
                    offset = start-first
                    frames = retained[offset:]
                    recording = encode(frames,start,zero,live_id,include_blueprint=after == -1,
                                       compact=bool(match[2]),prior=retained[:offset]) if frames else b""
                    self.send(recording,"application/octet-stream",{"X-Frame-Sequence":sequence})
                elif native_viewer and self.path == "/viewer-notices":
                    self.send((ROOT/"dashboard/viewer/THIRD_PARTY_NOTICES.md").read_bytes(),"text/plain; charset=utf-8")
                elif native_viewer and self.path == "/viewer-source/dependency-licenses.md":
                    self.send((VIEWER/"dependency-licenses.md").read_bytes(),"text/plain; charset=utf-8")
                elif native_viewer and self.path in ("/viewer-source/LICENSE-APACHE","/viewer-source/LICENSE-MIT"):
                    name = self.path.rsplit("/",1)[1]
                    self.send((ROOT/"dashboard/viewer/upstream/rerun"/name).read_bytes(),"text/plain; charset=utf-8")
                elif native_viewer and self.path in ("/viewer-source/Stack.tsx","/viewer-source/EmptyState.tsx",
                                                       "/viewer-source/ToolbarIconButton.tsx","/viewer-source/LICENSE"):
                    name = self.path.rsplit("/",1)[1]
                    self.send((ROOT/"dashboard/viewer/upstream/foxglove"/name).read_bytes(),"text/plain; charset=utf-8")
                elif self.path == "/api/live":
                    self.send(app.live())
                elif self.path == "/api/experiments":
                    self.send(experiments())
                elif self.path == "/api/witness-experiments":
                    self.send(witness_experiments())
                elif self.path == "/api/witness-recording":
                    path = ROOT / "evidence/witness-v1/native-replay.jsonl"
                    self.send(path.read_bytes() if path.is_file() else b"", "application/x-ndjson")
                elif self.path == "/api/recording":
                    path = ROOT / "dashboard/demo.jsonl"
                    self.send(path.read_bytes() if path.is_file() else b"", "application/x-ndjson")
                else:
                    self.send_error(404)
            except (OSError, RuntimeError, ValueError):
                self.send_error(500)

        def do_POST(self):
            if not self.valid_host() or self.headers.get("X-Workbench-Token") != app.token:
                return self.send_error(403)
            replay = re.fullmatch(r"/api/rerun/replay\.rrd(?:\?(compact=1&?)?(?:capture=(baseline|witness))?)?",self.path)
            if native_viewer and replay:
                length = self.headers.get("Content-Length","")
                if not re.fullmatch(r"[0-9]{1,8}",length) or not 0 < int(length) <= 40_000_000:
                    return self.send_error(413)
                try:
                    rows = parse_recording(self.rfile.read(int(length)).decode("utf-8-sig"))
                    name = {"baseline":"Replay QNX · Baseline", "witness":"Replay QNX · Witness"}.get(replay[2])
                    self.send(encode(rows,compact=bool(replay[1]),name=name),"application/octet-stream")
                except (TypeError,AttributeError,ValueError,OverflowError):
                    self.send_error(400)
                return
            action = self.path.removeprefix("/api/action/")
            if action not in ACTIONS or not self.path.startswith("/api/action/"):
                return self.send_error(404)
            supplied = self.headers.get("X-Workbench-Epoch")
            if supplied is not None or action in GUIDED_EPOCH:
                if (action not in (*GUIDED_EPOCH, "healthy") or
                        not re.fullmatch(r"[0-9]{1,20}", supplied or "") or not 0 < int(supplied) < 2**64):
                    return self.send_error(400)
                self.send(app.live(action, int(supplied)))
            else:
                self.send(app.live(action))

    print(f"Local workbench http://127.0.0.1:{port}/", flush=True)
    with ThreadingHTTPServer(("127.0.0.1", port), Handler) as server:
        server.serve_forever()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--ssh-port", type=int, default=22280)
    parser.add_argument("--key", type=Path, default=Path.home() / ".ssh/id_ed25519")
    parser.add_argument("--session", type=Path, default=ROOT / "build/prompt4/session.txt")
    parser.add_argument("--prepare", type=Path, help="Upload and launch a fresh guest session, then exit")
    parser.add_argument("--witness", choices=("1","degenerate"), help="Require witness in a new guest session")
    parser.add_argument("--stop-session", action="store_true", help="Stop the processes owned by this session")
    parser.add_argument("--storage-preflight", action="store_true", help="Read QNX storage and exit before live testing")
    parser.add_argument("--minimum-free-kib", type=int, default=MIN_GUEST_FREE_KIB)
    parser.add_argument("--demo-rrd", type=Path, help="Serve a saved RRD through the native file reader at /?demo=1")
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--legacy-only", action="store_true", help="Serve only the legacy dashboard without the Rerun SDK")
    modes.add_argument("--rerun", action="store_true", help="Start the native viewer (also the default)")
    args = parser.parse_args()
    if args.minimum_free_kib<=0:
        parser.error("--minimum-free-kib must be positive")
    if args.demo_rrd and (not args.demo_rrd.is_file() or args.demo_rrd.suffix.lower()!=".rrd"):
        parser.error("--demo-rrd requires an existing .rrd file")
    guest = Guest(args.key, args.ssh_port, args.session)
    if args.storage_preflight:
        try:
            guest.storage_preflight(args.minimum_free_kib)
        except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
            parser.exit(1,f"{error}\n")
    elif args.prepare:
        guest.prepare(args.prepare,args.witness)
    elif args.stop_session:
        guest.call('for f in safety.pid motion.pid sensor.pid; do kill "$(cat "$f")" 2>/dev/null || :; done')
    else:
        serve(Workbench(guest), args.port,not args.legacy_only,args.demo_rrd)


if __name__ == "__main__":
    main()
