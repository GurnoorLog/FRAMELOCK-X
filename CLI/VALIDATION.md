# CLI release validation

Independent validation on December 15, 2026 used a fresh Windows MinGW-w64 GCC 16.2 build. CTest passed and all 22 Python test methods passed. The malformed-recording cases include an escaped NUL key, which the parser now rejects before key lookup. A UBSan trap-mode build passed the same suite. Normal ASan/UBSan linking was unavailable with the installed MinGW runtime libraries.

The corrected CLI was cross-built with QNX SDP 8.0 for x86-64 and executed in a fresh isolated session on QNX 8.0. Host and guest matched the executable SHA-256 `cf3b0aa4074c3c87007e55725826f1eedcd8489b5d21b7645c537918602e76fb`. CLI status and snapshot matched the existing native client's state, reason, epoch, pose, error, outcome, and last committed transaction identifiers. Reply PIDs matched the safety and motion service startup records. Both returned `INIT / STARTUP` at zero pose. After stopping only the isolated session, both commands returned exit 4 and JSON with `QNX_SERVICE_UNAVAILABLE` and null pose.

The CLI links the original portable verifier and uses the existing native IPC transport. Native CLI calls are limited to `W_STATUS` and `W_POSE`. Offline verification emits `offline_only: true`, `qnx_authority_contacted: false`, and `motion_authorized: false`. Event 6 reports 0.202511063 m against 0.035145756 m and no applied motion, the same recorded evidence that Studio rounds to 202.5 mm and 35.1 mm.

## Historical implementation validation

The following handoff report predates the independent runtime run above.


Date: 2026-12-15
Workspace: `C:\Users\tambe\Desktop\hacktons\QNX_hack\CLI`
Host: Windows x86-64, MSYS2 MinGW-w64 GCC 16.2.0, CMake 4.2.3, Ninja,
Python 3.13 (test runner via CTest; tests also run directly with Python).

All implementation and build outputs are inside `CLI/`. Parent project files
were read only; the pre-existing modified files in `dashboard/` and
`docs/signature-ui/` were not touched. Build artifacts are in `CLI/build/`.

## Result summary

| Area | Result | Basis |
| --- | --- | --- |
| Windows host build | **PASS** | CMake configure + Ninja build succeeded with `-Wall -Wextra -Wpedantic -Werror -fno-fast-math`; executable `build/framelock.exe` produced and exercised. |
| Automated tests | **PASS** | CTest `1/1` passed; `tests/test_cli.py` ran 22 test methods, all passing. |
| Recording fidelity | **PASS** | Demo and witness source values compared field-for-field against JSON output; event 6 optical fault values originate from the recording; expected verifier sequence for `recovery.flx` matches parent `tests/test_replay.cmake` expectations. |
| JSON output | **PASS** | All six JSON schemas produced valid JSON parsed with Python `json.loads`; no ANSI sequences; valid commands wrote no stderr. |
| Native QNX cross-build | **PASS** | `qcc` cross-compile with `-Werror` produced `build/qnx/framelock`; readelf confirmed ELF64 x86-64 with QNX interpreter `/usr/lib/ldqnx-64.so.2`. |
| Native QNX runtime | **BLOCKED** | SSH endpoint `127.0.0.1:22280` refused connection; guest VM was not running/started, so no native command was executed. |
| **Module reports** | **Windows: PASS**<br>**Native QNX: PARTIAL**<br>**Recording fidelity: PASS**<br>**JSON output: PASS** | Native QNX is PARTIAL because the cross-build and ELF validation pass while runtime validation is blocked/untested. |

## Commands and observed results

### Windows host build

```bash
export PATH="/c/msys64/mingw64/bin:$PATH"
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Observed: configure detected GNU 16.2.0; build compiled all CLI sources plus
`../core/se2.c`, `../core/verifier.c`, and linked
`build/framelock.exe` with warnings treated as errors. No warnings or errors.

### Automated tests

```bash
ctest --test-dir build --output-on-failure
```

Observed test list (22 methods, all OK):

- `CommandBasics`: help/version, invalid arguments, missing files.
- `RecordingInspection`: replay demo summary, optical fault values match source,
  healthy motion, unknown transaction outcome, explicit recovery evidence,
  mixed-schema witness recording, wrapped recording with skipped harness
  summary line, portable replay recording, raw QNX event log.
- `JsonOutput`: replay/inspect JSON matches source, wrapped null `time_ns` and
  skipped summary JSON, witness report fidelity and unknown outcome, demo report
  summary counts, offline-only verify JSON, verify text and `.flx` report,
  report JSON flag and config validation, host-unavailable status/snapshot JSON.
- `MalformedInput`: malformed recordings are transactional; verify rejects JSON
  recordings and malformed scenarios/duplicate-key config.

Observed summary: `100% tests passed, 0 tests failed out of 1`; test duration
about 1.5–1.7 s.

### Recording fidelity evidence

Read directly from the source files and checked by the tests:

- `../dashboard/demo.jsonl`, event 6, source values:
  `decision.ab_m = 0.202511063`, `decision.ab_limit_m = 0.035145756`,
  `decision.state = HOLD_AMBIGUOUS`, `decision.reason = AMBIGUOUS`,
  `result.state = HOLD_AMBIGUOUS`, `result.reason = RECOVERY_REQUIRED`,
  `motion.applied = 0`, `result.command = 7`,
  `decision.epoch = 6504392067072`, `time_ns = 6510609892379`.
  CLI text and JSON show these exact values; the test derives expected strings
  from the JSONL rather than hardcoding the example outputs.
- Report/inspect JSON for all 24 demo frames and all 37 witness frames compared
  equal to source fields (`result`, `decision`, `motion`, `observations`,
  `registration`, `planned`, `derived_limits`, `events`, action, time_ns).
- `../evidence/witness-v1/native-replay.jsonl`, event 31: `result.outcome = 2`,
  `result.error = 3`, `result.state = HOLD_STALE`, `result.reason = STALE`;
  CLI prints `UNKNOWN - no confirmed commit; reconcile with the authority
  snapshot.`
- `../evidence/witness-v3/native-recovery.jsonl`: 106 wrapped frame records plus
  1 harness summary line (no `frame`); CLI reports 106 events and
  `1 harness summary line skipped (no workbench frame)`, and preserves the
  recorded `time_ns: null` restart frame as `null`.
- `../evidence/prompt1-replay.jsonl`: 11 portable replay events; event 3 shows
  `HOLD_FAULT / OUTLIER_HYPOTHESIS`, pair 0-1 distance 0.200000000 m
  (200.000000 mm) against tolerance 0.039000000 m, `DISAGREE`.
- `../evidence/prompt2-e2e.jsonl`: 444 raw QNX events loaded and replayed;
  JSON event 0 matches the source record fields.
- `.flx` recovery fixture: 11 verifier events with reasons
  `AGREEMENT, GRANTED, CONSUMED, AMBIGUOUS, RECOVERY_PENDING` (x4),
  `RECOVERED, GRANTED, AMBIGUOUS`, verdicts `HOLD, ALLOW, ALLOW, HOLD...`,
  and event 3 pair 0-1 distance 0.2 m / tolerance 0.039 m, source 1
  `age_ns = 10000000`, hypothesis `null`. These match the parent
  `tests/test_replay.cmake` deterministic expectations.

### JSON output validation

All commands below were parsed successfully with Python's `json.loads`:

- `report --file ../dashboard/demo.jsonl` → `framelock-cli-report/1`,
  24 events, summary counters derived from the records.
- `report --file ../evidence/witness-v1/native-replay.jsonl` →
  `framelock-cli-report/1`, 37 events, mixed `schema_versions: [1, 2]`.
- `report --file ../evidence/witness-v3/native-recovery.jsonl` →
  `framelock-cli-report/1`, 106 events, `skipped_source_lines: 1`.
- `report --file ../tests/fixtures/recovery.flx` → offline-only report,
  `mode: offline-portable-verifier`, `qnx_authority_contacted: false`,
  `motion_authorized: false`, 11 events.
- `verify --file ../tests/fixtures/recovery.flx --json` →
  `framelock-cli-verify/1`, same offline-only flags.
- `inspect --file ../dashboard/demo.jsonl --event 6 --json` →
  `framelock-cli-event/1`, source decision/motion/observations exact.
- `inspect --file ../evidence/witness-v3/native-recovery.jsonl --event <null-time-frame> --json`
  → `time_ns: null`, `skipped_source_lines: 1`.
- `replay --file ../evidence/witness-v1/native-replay.jsonl --json` →
  `framelock-cli-replay/1`, 37 events, `schema_versions: [1, 2]`.
- `status --json` on Windows host → `framelock-cli-status/1`, exit 4,
  `available: false`, `connected: false`, `read_only: true`, fields null with
  `connection_error.kind: QNX_IPC_UNAVAILABLE`.
- `inspect --snapshot --json` on Windows host → `framelock-cli-snapshot/1`,
  exit 4, `authority: motion`, `read_only: true`, fields null with
  `connection_error.kind: QNX_IPC_UNAVAILABLE`.

Also verified: all JSON and redirected text outputs contain no ESC bytes;
`--no-color` and piped output contain no ANSI escapes; malformed inputs return
exit `5` with empty stdout and a stderr diagnostic.

### QNX cross-build

```bash
cmd.exe //c build-qnx.cmd
```

Observed output:

```text
qcc -Vgcc_ntox86_64 -D_QNX_SOURCE -std=c11 -Wall -Wextra -Wpedantic -Werror -fno-fast-math -I"...\CLI\include" -I"...\CLI\..\core" -I"...\CLI\..\qnx" src\*.c ..\core\se2.c ..\core\verifier.c ..\qnx\ipc.c -lm -o "...\CLI\build\qnx\framelock"
Verified QNX Neutrino x86-64 ELF: "...\CLI\build\qnx\framelock"
```

The script produced `build/qnx/framelock` and
`build/qnx/framelock.readelf.txt`, checking ELF64 x86-64 class, machine, and
the QNX `/usr/lib/ldqnx-64.so.2` program interpreter.

### Native QNX runtime attempt and blocker

The documented host-side VM endpoint and existing deployment conventions were
probed without starting or altering any service:

```bash
netstat -ano | grep 22280          # no listener found
ssh -o ConnectTimeout=5 -o StrictHostKeyChecking=yes \
    -o UserKnownHostsFile=../build/recovery/qnx-known-hosts \
    -i ~/.ssh/id_ed25519 -o IdentitiesOnly=yes -o BatchMode=yes \
    -o PreferredAuthentications=publickey -p 22280 qnxuser@127.0.0.1 "uname -a"
# ssh: connect to host 127.0.0.1 port 22280: Connection refused (exit 255)
```

No QNX guest was running, and no VM was launched (to avoid interfering with the
other agent's simulator/test sessions). Therefore native `status` and
`inspect --snapshot` behavior on QNX is **not validated**, and no claim of
native QNX validation is made. The host fallback path for unavailable QNX
service was validated (exit 4 with explicit null JSON and text diagnostics).

## Limitations not covered by this validation

- Native QNX execution, live IPC replies, endpoint discovery inside a QNX
  deployment directory, and native `--json` status/snapshot values are
  untested.
- MSVC compilation and Linux/macOS builds were not tested.
- TTY color rendering was not visually inspected in an interactive terminal;
  automated tests verified ANSI suppression on redirected/`--no-color` output.
  Interactive color codes are enabled only when `isatty(stdout)` is true.
