# framelock CLI

`framelock` is the command-line interface for FRAMELOCK-X. It inspects frozen
FRAMELOCK-X recordings, evaluates portable `.flx` scenarios with the original
`core/verifier.c` implementation, emits machine-readable JSON, and exposes
read-only QNX diagnostics through the existing `qnx/ipc.c` client. It is a
client and inspector, not a second motion authority.

The CLI needs only a C11 runtime. It does not require a browser, Rerun, Node.js,
a web server, a graphical desktop, or Python at runtime. Python is used only by
the automated test suite.

Validation status: **Windows PASS, Native QNX PARTIAL (cross-build PASS, guest
runtime BLOCKED), Recording fidelity PASS, JSON output PASS.** Details and raw
evidence are in [VALIDATION.md](VALIDATION.md).

## Quick start (Windows host)

Tested from this `CLI/` directory with MSYS2 MinGW-w64 GCC 16.2 and Ninja:

```bash
export PATH="/c/msys64/mingw64/bin:$PATH"
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/framelock.exe --version
./build/framelock.exe inspect --file ../dashboard/demo.jsonl --event 6
```

The fastest judge check is the `inspect` command above: it reads the recorded
optical registration fault directly from `../dashboard/demo.jsonl` and prints
the source values (202.511063 mm separation against a 35.145756 mm limit,
`HOLD_AMBIGUOUS` / `AMBIGUOUS`, motion not committed) with offline scope clearly
stated.

Build outputs stay inside `CLI/build/`. In a Windows `cmd.exe` session use:

```bat
set PATH=C:\msys64\mingw64\bin;%PATH%
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Release
cmake --build build
build\framelock.exe inspect --file ..\dashboard\demo.jsonl --event 6
```

If `C:\msys64\mingw64\bin` is not on `PATH` when running the executable, add it
as shown above so the MinGW runtime libraries resolve.

## Relation to the native verifier and QNX authority

- **Offline verification:** `verify` and `report` on `.flx` scenarios compile
  the existing `../core/se2.c` and `../core/verifier.c` directly into the
  executable and call the original portable verifier API. The CLI does not
  reimplement verification math. The JSON output states
  `"offline_only": true`, `"qnx_authority_contacted": false`, and
  `"motion_authorized": false`; verifier `ALLOW` is an offline verdict only
  and never authorizes QNX motion. `verify` is not a way to send a transaction
  or bypass recovery.
- **Recorded inspection:** `replay`, `inspect`, and `report` on JSONL
  recordings are purely offline. They copy recorded identifiers, timestamps,
  observations, residuals, thresholds, decisions, and motion outcomes from the
  file verbatim; unavailable values remain `null`/`unavailable`. The CLI never
  derives or fabricates measurements.
- **Native QNX diagnostics:** `status` sends only the existing read-only
  `W_STATUS` request to the `safety` role. `inspect --snapshot` sends only the
  read-only `W_POSE` request to the `motion` role. Both reuse `../qnx/ipc.c`
  wire framing, endpoint discovery, timeout, and reply validation. The CLI
  adds no pose writes, recovery triggers, bypasses, IPC changes, or safety
  policy changes. A recorded or offline decision is never presented as a
  QNX-confirmed transaction.

FRAMELOCK-X's commit IDs, epochs, sessions, outcomes, and recovery state always
come from the source record or native IPC reply. In particular, recorded
`HOLD`/`AMBIGUOUS` events are successful inspections (exit `0`), not tool
failures.

## Commands

```text
framelock --help
framelock --version
framelock status
framelock inspect --file PATH --event N
framelock inspect --snapshot
framelock replay --file PATH
framelock replay --file PATH --event N
framelock verify --file PATH [--config PATH]
framelock report --file PATH [--config PATH]
```

Common options: `--json`, `--no-color`, `--help`/`-h`. Options may use either
`--file PATH` or `--file=PATH` form; the same applies to `--event` and
`--config`.

- `status` — read read-only safety status; text or `--json`.
- `inspect` — inspect one zero-based recorded event with full observations,
  pairwise distances/limits, decision, witness (when recorded), and motion
  transaction outcome; or read a native pose snapshot with `--snapshot`.
- `replay` — summarize a recording table, or show one event with `--event N`.
  Supports workbench frames (schema 1 and 2), portable replay-event JSONL, and
  raw QNX event JSONL.
- `verify` — evaluate a portable `.flx` scenario with the original verifier.
  Requires the `.flx` scenario format; JSON recordings are rejected with exit
  `5` because they lack complete stateful verifier inputs. The default config
  is found by probing `../core/verifier.defaults.toml`,
  `core/verifier.defaults.toml`, `../../core/verifier.defaults.toml`, and
  paths relative to the executable; pass `--config PATH` to be explicit.
- `report` — always emits JSON. For JSONL recordings it produces source events
  plus summary counts; for `.flx` scenarios it emits the offline verification
  report. `--json` is accepted and redundant for `report`.

### Recording formats

- `workbench_frame` schema 1 and schema 2, including wrapper records of the
  form `{"case": "...", "frame": {...}, ...}`. Real recordings can mix schema
  1 and schema 2 frames; the CLI preserves each frame's own `schema` and
  reports `schema_versions: [1, 2]`. A `time_ns` of `null` (recorded on some
  restart frames) is preserved as `null`.
- Harness summary lines with `case` and `status` but no `frame` (present in
  `../evidence/witness-v3/native-recovery.jsonl`) are skipped and counted as
  `skipped_source_lines` / a `note` line; they are not treated as events.
- `replay_event` portable verifier replay JSONL, e.g.
  `../evidence/prompt1-replay.jsonl`, 11 events.
- Raw `qnx_event` JSONL, e.g. `../evidence/prompt2-e2e.jsonl`, 444 events.

## Example outputs

All examples below are real output captured from `build/framelock.exe`.

### Inspect the recorded optical fault

```bash
./build/framelock.exe inspect --file ../dashboard/demo.jsonl --event 6
```

```text
FRAMELOCK-X  event inspection
  file                     ../dashboard/demo.jsonl
  format                   workbench_frame (schema 1)  events: 24
  event index              6
  scope                    recorded data; offline inspection (no live service contacted)

EVENT
  action                   fault
  time_ns                  6510609892379
    registration (m/rad) x 0.000000000000 m    y 0.000000000000 m    heading 0.000000000000 rad
    planned (m/rad)    x 0.027957272594 m    y 0.007167815650 m    heading 0.014000000000 rad

AUTHORITY RESULT (recorded QNX CLI reply)
  state / reason           HOLD_AMBIGUOUS / RECOVERY_REQUIRED
  allow                    no (0)
  epoch                    6504392067072
  instance                 6504392067072
  session                  26017568268291
  command id               7
  command epoch            6504392067072
  expiry_ns                0
  age_ns                   0
  recovery                 0
  error                    0
  transaction outcome      KNOWN (0)
  last committed           epoch 6504392067072  session 26017568268291  command 6
  pose                     x 0.023969560303 m  y 0.006119888801 m  heading 0.012000000000 rad

OBSERVATION DECISION (recorded QNX safety reply)
  state / reason           HOLD_AMBIGUOUS / AMBIGUOUS
  ...
  pair ab  distance 0.202511063 m (202.511063 mm)     limit 0.035145756 m (35.145756 mm)      EXCEEDS
  pair ac  distance 0.000203831 m (0.203831 mm)       limit 0.035145756 m (35.145756 mm)      WITHIN  (limit from recorded derived_limits)
  pair bc  distance 0.202612421 m (202.612421 mm)     limit 0.035145756 m (35.145756 mm)      EXCEEDS  (limit from recorded derived_limits)

MOTION TRANSACTION (recorded motion client)
  ...
  applied                  no (0)
  ...
  reported pose            x 0.023969560303 m  y 0.006119888801 m  heading 0.012000000000 rad

TRANSACTION OUTCOME
  NOT COMMITTED - proposal rejected or held; pose unchanged.
```

(The `...` markers above stand for the complete observation rows, witness/
decision identifiers, and motion delta printed by the actual command; those
lines are omitted only from this README excerpt. `pair ac/bc` limits are taken
from the recorded `derived_limits` and labelled as such.)

### Replay summary

```bash
./build/framelock.exe replay --file ../dashboard/demo.jsonl
```

```text
FRAMELOCK-X  recording replay
  file                     ../dashboard/demo.jsonl
  format                   workbench_frame (schema 1)  events: 24
  scope                    recorded data; offline inspection (no live service contacted)

  #  ACTION     RESULT STATE/REASON               DECISION STATE/REASON              SEP_MM   LIMIT_MM  MOTION
  0  healthy    VERIFIED/CONSUMED                 VERIFIED/AGREEMENT               0.824495  35.120418  committed
  1  healthy    VERIFIED/CONSUMED                 VERIFIED/AGREEMENT               1.483617  35.359454  committed
  ...
  6  fault      HOLD_AMBIGUOUS/RECOVERY_REQUIRED  HOLD_AMBIGUOUS/AMBIGUOUS       202.511063  35.145756  not committed
  ...
 23  healthy    VERIFIED/CONSUMED                 VERIFIED/AGREEMENT               1.939122  35.248032  committed

units: separation and limit in millimetres; 24 recorded events
```

### Offline verification of the `.flx` recovery scenario

```bash
./build/framelock.exe verify --file ../tests/fixtures/recovery.flx
```

```text
FRAMELOCK-X  offline verification
  scope                  portable verifier library (core/verifier.c)
  authority              offline evaluation only; no QNX service contacted; no motion authorized
  config                 ../core/verifier.defaults.toml
  file                   ../tests/fixtures/recovery.flx

  #  EVENT          NOW_NS  STATE           VERIFIER  REASON            RECOV  EPOCH
  0  evaluate   1000000000  VERIFIED        HOLD      AGREEMENT             0      1
  1  authorize  1000000000  VERIFIED        ALLOW     GRANTED               0      1
  2  consume    1001000000  VERIFIED        ALLOW     CONSUMED              0      1
  3  evaluate   1040000000  HOLD_AMBIGUOUS  HOLD      AMBIGUOUS             0      1
  4  begin      1041000000  REVALIDATING    HOLD      RECOVERY_PENDING      0      2
  5  evaluate   1080000000  REVALIDATING    HOLD      RECOVERY_PENDING      1      2
  6  finish     1080000000  REVALIDATING    HOLD      RECOVERY_PENDING      1      2
  7  evaluate   1120000000  REVALIDATING    HOLD      RECOVERY_PENDING      2      2
  8  finish     1120000000  VERIFIED        HOLD      RECOVERED             2      2
  9  authorize  1121000000  VERIFIED        ALLOW     GRANTED               2      2
 10  evaluate   1160000000  HOLD_AMBIGUOUS  HOLD      AMBIGUOUS             0      2

VERIFIER ALLOW is an offline portable-verifier result only; it never grants QNX motion authority.
```

### Unavailable QNX service on a host build

```bash
./build/framelock.exe status; echo "exit=$?"
```

```text
FRAMELOCK-X  status
  transport              none (host build)
  authority              safety (unavailable)
  connection             UNAVAILABLE
  detail                 QNX service unavailable: native IPC requires QNX Neutrino x86-64
  state                    unavailable
  epoch                    unavailable
  pose                     unavailable
exit=4
```

`inspect --snapshot` produces the analogous read-only `motion` snapshot report
with exit `4` on hosts and on QNX when the service cannot be reached.

### Recovery, unknown outcome, and witness evidence

```bash
./build/framelock.exe inspect --file ../dashboard/demo.jsonl --event 8
./build/framelock.exe inspect --file ../dashboard/demo.jsonl --event 11
./build/framelock.exe inspect --file ../evidence/witness-v1/native-replay.jsonl --event 31
./build/framelock.exe inspect --file ../evidence/witness-v1/native-replay.jsonl --event 1
./build/framelock.exe replay --file ../evidence/witness-v3/native-recovery.jsonl
```

- Demo event 8 (`begin`) / event 11 (`finish`) show recorded explicit recovery:
  `REVALIDATING / RECOVERY_PENDING` then `VERIFIED / RECOVERED` with no new
  motion transaction in those control events.
- Witness event 31 (`result.outcome=2`, `error=3`) prints
  `UNKNOWN - no confirmed commit; reconcile with the authority snapshot.` and
  the exact recorded `HOLD_STALE / STALE` state.
- Witness event 1 prints the recorded independent witness ranges and
  `WITNESS_DISAGREEMENT` evidence.
- `witness-v3/native-recovery.jsonl` reports 106 frame events plus
  `1 harness summary line skipped (no workbench frame)`.

## JSON output specification

`--json` is supported by `status`, `inspect`, `replay`, and `verify`; `report`
always emits JSON. Every valid JSON output is a single pretty-printed UTF-8
object. Keys are emitted in a stable order; there are no ANSI escapes; valid
commands write nothing to stderr. On command errors, stdout stays empty and a
single `framelock: <category>: <detail>` diagnostic is written to stderr
together with the exit code.

Common conventions:

- Unavailable or absent values are explicitly `null`, never zero-filled or
  omitted where the schema names them.
- Numeric fields copied from recordings retain the source values; verifier
  results come directly from the verifier API. `hypothesis` is `null` when the
  verifier reports no source, otherwise the source index. `command` is `null`
  or `{id, epoch, session}`.
- `offline_only`, `qnx_authority_contacted`, and `motion_authorized` appear on
  offline recording/verification schemas and never claim native confirmation.
  `status` and `inspect --snapshot` report `read_only: true`.

| Schema | Emitted by | Top-level fields |
| --- | --- | --- |
| `framelock-cli-status/1` | `status --json` | `schema`, `command`, `platform` (`windows`/`qnx`/`host`), `transport` (`qnx-ipc-v2`/`none`), `authority` (`safety`), `read_only`, `connected`, `available`, `connection_error` (`null` or `{kind, errno, message}`), `pid`, `state`, `reason`, `allow`, `epoch`, `instance`, `session`, `pose` (`{x_m, y_m, heading_rad}` or `null`), `expiry_ns`, `age_ns`, `recovery`, `hypothesis`, `hypothesis_code`, `error`, `outcome`, `outcome_name`, `commit_ns`, `last_committed` (`{epoch, session, command}` or `null`) |
| `framelock-cli-snapshot/1` | `inspect --snapshot --json` | `schema`, `command`, `mode` (`snapshot`), `platform`, `transport`, `authority` (`motion`), `read_only`, `connected`, `available`, `connection_error`, `pid`, `state`, `reason`, `epoch`, `pose`, `last_committed`, `error`, `outcome`, `outcome_name` |
| `framelock-cli-replay/1` | `replay --json` | `schema`, `command`, `offline_only`, `source`, `summary`, `events[]` |
| `framelock-cli-event/1` | `inspect --json`, `replay --event N --json` | `schema`, `command`, `offline_only`, `file`, `format`, `schema_version` (single-schema workbench only), optional `skipped_source_lines`, `index`, `event` |
| `framelock-cli-report/1` | `report` | `schema`, `command`; JSONL recordings add `offline_only`, `source`, `summary`, `events[]`; `.flx` scenarios add `mode`, `offline_only`, `qnx_authority_contacted`, `motion_authorized`, `scope`, `source`, `summary`, `events[]` |
| `framelock-cli-verify/1` | `verify --json` | Same shape as the `.flx` report with schema `framelock-cli-verify/1` and `command: "verify"` |

`source` for recordings contains `file`, `format`
(`workbench_frame`, `replay_event`, or `qnx_event`), `event_count`, and for
workbench frames either `schema_version` or `schema_versions: [1, 2]`; when
harness summary lines were skipped it also contains `skipped_source_lines`.
`source` for `.flx` verification/report contains `file`,
`format: "flx-scenario"`, and `config`.

`summary` for recordings contains `event_count` plus format-specific counters:

- workbench: `actions`, `result_states`, `result_reasons`, `decision_states`,
  `transaction_outcomes` (`KNOWN`, `UNAVAILABLE`, `UNKNOWN`), `motion`
  (`committed`, `not_committed`, `unknown`, `unavailable`, `no_transaction`);
- portable replay: `events`, `states`, `reasons`, `verifier_verdicts`;
- raw QNX events: `events`, `states`, `reasons`.

`events[]` entries always start with `index` and `kind` (`workbench_frame`,
`replay_event`, or `qnx_event`). For workbench frames, the following source
fields are copied verbatim when present: `schema`, `action`, `time_ns`
(including `null`), `case` (from a wrapper), `result`, `decision`, `motion`,
`observations`, `registration`, `planned`, `derived_limits`, and `events`. For
`replay_event` and `qnx_event` formats every source field is copied verbatim
under the event object. No measurement, residual, timestamp, decision, or
recovery outcome is synthesized by the CLI.

`.flx` verification/report events contain `index`, `event`, `state`, `reason`,
`verifier_allow` (bool), `verifier_verdict` (`HOLD`/`ALLOW`), `now_ns`,
`epoch`, `valid_until_ns`, `recovery_count`, `hypothesis`, `command`,
`sources[]` (`source`, `reason`, `age_ns`, `epoch`, `session`, `sequence`,
`capture_ns`, `receipt_ns`, `radius_m`, `radius_rad`), and `pairs[]`
(`first`, `second`, `agree`, `distance_m`, `angle_rad`, `tolerance_m`,
`tolerance_rad`), matching the original verifier output.

## Exit codes

| Code | Meaning |
| --- | --- |
| `0` | Command succeeded. A recorded `HOLD`, `AMBIGUOUS`, or offline verifier `HOLD` is a successful inspection/verification. |
| `1` | I/O or internal failure (for example, cannot read/write or out of memory). |
| `2` | Invalid arguments, unknown option/command, or out-of-range event index. |
| `3` | Missing recording, scenario, or configuration file. |
| `4` | QNX service unavailable (also returned by host builds for `status` and `inspect --snapshot`; JSON is still emitted when `--json` is used). |
| `5` | Invalid or malformed evidence, recording, scenario, or configuration. |

## Tests

Automated tests use Python's standard library and the parent project fixtures;
the CLI itself has no Python dependency. Temporary malformed inputs are created
inside `CLI/build/` and removed after the test run.

```bash
ctest --test-dir build --output-on-failure
# or directly:
python tests/test_cli.py --cli build/framelock.exe
```

The suite has 22 test methods covering: help/version, invalid arguments, missing
files, valid inspection, healthy motion, the recorded optical fault, unknown
transaction outcome, explicit recovery evidence, mixed schema/real witness
recordings, wrapped recordings with skipped harness summary lines, portable
replay events, raw QNX event logs, JSON validity and source fidelity across
recordings, offline verify/report scope and exact verifier expectations,
host-unavailable `status`/`inspect --snapshot`, no-color/redirect behavior, and
transactional rejection of malformed recordings, scenarios, and configs.

## Native QNX build and integration

The cross-build script uses the licensed QNX SDP environment and the existing
`../qnx/ipc.c`, `../core/se2.c`, and `../core/verifier.c` sources:

```bat
build-qnx.cmd "%USERPROFILE%\qnx800"
```

(Tested through Git Bash as `cmd.exe //c build-qnx.cmd`.) It invokes `qcc`
with `-Vgcc_ntox86_64 -D_QNX_SOURCE -std=c11 -Wall -Wextra -Wpedantic -Werror
-fno-fast-math`, writes `CLI/build/qnx/framelock`, and verifies with
`ntox86_64-readelf` that the artifact is an ELF64 x86-64 executable using
`/usr/lib/ldqnx-64.so.2`; the transcript is
`CLI/build/qnx/framelock.readelf.txt`.

To integrate on a QNX 8.0 x86-64 guest, in an isolated deployment directory:

1. Build the QNX binary with the command above.
2. Copy `CLI/build/qnx/framelock` to the guest using the project's existing
   deployment transport (the same SSH/SCP conventions as
   `../tools/deploy-qnx-ipc.ps1`; no parent files are modified by the CLI).
3. Run it in the same working directory as the existing safety/motion services
   so the existing endpoint discovery finds `safety.endpoint` and
   `motion.endpoint`:

```sh
./framelock status
./framelock status --json
./framelock inspect --snapshot
./framelock inspect --snapshot --json
```

`status` calls `W_STATUS` on `safety`; `inspect --snapshot` calls `W_POSE` on
`motion`. Both are read-only and leave the native IPC protocol and safety
policy untouched. No live command is provided to write a pose, start recovery,
or bypass the safety verifier; explicit recovery evidence is inspected from
recordings.

**Native runtime validated.** On QNX 8.0 x86-64, read-only status and pose inspection matched the existing native client and service identities. Both commands returned exit 4 and a null pose after the isolated services stopped. See [VALIDATION.md](VALIDATION.md).

## Known limitations

- Runtime coverage used an isolated simulator at its startup pose. Host builds return exit 4 for native operations.

- `verify` supports only the portable `.flx` scenario format. JSON recordings
  do not carry complete stateful verifier inputs and are rejected with exit `5`
  and a diagnostic explaining why.
- The CLI is read-only with respect to QNX. It cannot commit a pose, issue a
  recovery command, or act as a safety authority; those operations remain with
  the existing native services and the parent project's tools.
- `inspect --snapshot` can report only the fields present in the existing
  `W_POSE` reply (`framelock_motion_sim.c` does not include session/instance/
  expiry/recovery fields in that reply), so those fields are absent from the
  snapshot JSON rather than fabricated.
- ANSI color is enabled only when stdout is a terminal and neither `--no-color`
  nor a non-empty `NO_COLOR` is set; redirected output and JSON never contain
  escapes. Narrow terminals drop optional columns (MOTION first, then
  SEP_MM/LIMIT_MM on workbench tables; trailing verification columns when
  needed). Width comes from `COLUMNS` when set and otherwise the console/window
  query or an 80-column fallback.
- MSVC compile flags are present in `CMakeLists.txt` (`/W4 /WX /fp:strict`) but
  were not exercised here; the validated Windows compiler is MinGW-w64 GCC
  16.2. Linux/macOS builds were not tested and are not claimed.
- The WASM/dashboard frontend and parent build files are outside this CLI and
  were not modified.
