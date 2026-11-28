# FRAMELOCK-X native viewer integration

This report records the embedded viewer at `2fd34df`. The current default workbench and its setup are described in [Full native Rerun workbench](FULL_NATIVE_VIEWER_REPORT.md).

**PASS** on `codex/real-viewer-integration`. Tested against the QNX 8.0 x86-64 simulator and the pinned Rerun 0.44.0 viewer. Main remains at `07fd70d`, the witness control branch remains at `529a317`, and the release source ZIP retained SHA-256 `D245A03C5103AB930303F8AC4E444AE3D33A6E72717F260C9937FC5E2ABBCC7F`.

## Build and run

From the repository root, use a Python environment dedicated to the viewer and build the pinned browser bundle. The existing WebGL renderer runs locally in Chrome, Edge, or another supported browser.

```powershell
python -m venv build/real-viewer/venv
$python = 'build/real-viewer/venv/Scripts/python.exe'
& $python -m pip install -r dashboard/viewer/requirements.txt
Push-Location dashboard/viewer
npm ci
npm run build
Pop-Location
```

Prepare a private simulator session using the existing [QNX setup](QNX_SETUP.md). Build guest binaries with `dashboard/build-guest.cmd` as described in the [dashboard README](../dashboard/README.md). Use `--witness 1` only to enable the existing experimental witness in the QNX session.

```powershell
$session = 'build/real-viewer/viewer.session'
& $python dashboard/gateway.py --prepare build/workbench --session $session --witness 1
& $python dashboard/gateway.py --rerun --session $session --port 8778
```

Open `http://127.0.0.1:8778/`. Replay opens the checked-in baseline capture. **Witness** loads the frozen witness recording. **Open file** imports a FRAMELOCK-X JSONL recording. In the spatial workspace the native Rerun time panel owns play, pause, stepping, scrub, and timeline selection. **Live** follows records from the private QNX session. **Run scenario** and the guided recovery controls continue to call the existing gateway actions. **Offline** detaches the active viewer. The workspace toggle restores the previous frontend, and starting the gateway without `--rerun` also starts the previous frontend without the optional SDK.

Export through the **RRD** and **RBL** buttons, or generate files from an archived recording before launching the gateway.

```powershell
& $python dashboard/rerun_adapter.py dashboard/demo.jsonl build/real-viewer/baseline.rrd build/real-viewer/workbench.rbl
& $python dashboard/rerun_adapter.py evidence/witness-v1/native-replay.jsonl build/real-viewer/witness.rrd build/real-viewer/witness.rbl
```

## Data pipeline

Replay conversion preserves the input JSONL and processes it in Python, retaining full integer precision for QNX identifiers. Live uses an authenticated same-origin GET with a cursor over the existing bounded gateway event buffer. The SDK provides RRD batches under one recording ID per gateway run. The browser sends them to `WebViewer.openChannel().sendRrd()`. The public SDK `serve_grpc` API was considered. Binary ingestion through the existing loopback gateway reuses its session and token without creating a separate data listener.

`QNX elapsed` is the difference in nanoseconds from the first recorded `time_ns`. The origin is retained throughout Live. Each event also carries the deterministic `QNX event` sequence, including events with an unavailable clock. Live follows that sequence so even timestamp-free QNX status replies can reconcile an outcome. The Rerun replay cursor synchronizes the app inspector. When multiple events share a timestamp, the elapsed view chooses the last matching event and the sequence timeline can address each individually.

| Recording content | Native Rerun presentation |
| --- | --- |
| Authoritative committed pose and heading | `/world/committed` and `/world/heading` in the 2D view |
| Encoder, optical, registration references | `/world/observation/0`, `/1`, `/2`, with captured validity and uncertainty |
| Proposed or held movement | `/world/proposal`, separate from committed pose |
| Witness landmarks, residuals, thresholds, uncertainty | `/world/witness` and `/residuals`, in metres |
| Verifier state, fault reason, recovery and transaction records | `/events` text and state, with decimal string identifiers and QNX timing metadata |

Live disconnect marks the recording as retained and removes current-pose authority from the FRAMELOCK-X inspector. A frame with an unknown reply clears the authoritative native pose at that timestamp. The next confirmed QNX frame can reconcile it. Historical marks are still inspectable. Absolute identifiers are stored as strings. The visualization uses Rerun's Float32 spatial rendering. The quantitative inspector retains the existing precision and reads the original QNX response. The adapter receives only workbench telemetry available from QNX.

The RRD routes encode recorded events and status replies. Motion requests still go through the existing authenticated gateway action and native QNX IPC. Only the QNX safety service commits the authoritative simulated pose. The release commits, frozen evidence, and native authority source were used directly for validation.

[Upstream component and license mapping](UI_UPSTREAM_INTEGRATION.md) identifies the exact Rerun, Foxglove, SDK and npm versions. The native Rerun renderer and layout are provided by Wasm. The Foxglove `Stack`, `ToolbarIconButton`, and `EmptyState` are the original MPL-2.0 React source files used around that canvas. Their notices and source are available from the **Notices** control.

## Browser evidence

`dashboard/test-browser.mjs --rerun` writes captures to `WORKBENCH_SCREENSHOTS`. Add `--live` with a fresh witness-enabled QNX session to exercise real native samples and guided recovery. Set `WORKBENCH_URL` to the gateway URL. To test disconnection, set `WORKBENCH_TEST_SESSION` to the private session that the test may stop. Keep this variable unset for other sessions.

| Requested view | Capture under `build/real-viewer/screenshots/` | What it shows |
| --- | --- | --- |
| Native Rerun only | `upstream-rerun.png` | Chrome captured only the native Wasm canvas, including the original upstream timeline, plots, and command controls |
| Embedded Replay | `embedded-replay-1440.png`, `embedded-replay-1920.png`, `embedded-replay-390.png` | The same native canvas with FRAMELOCK-X’s recorded fault, decision inspector, and Replay source label |
| Historical Foxglove source reuse | `foxglove-source-components-1440.png` | `EmptyState` in Offline and `Stack` with `ToolbarIconButton` in the header |
| Integrated workbench | `workbench-1440.png` | Native spatial and time views surrounded by the existing FRAMELOCK-X workbench |
| Live, witness, and recovery | `live-qnx-1440.png`, `witness-replay-1440.png`, `witness-unknown-1440.png`, `witness-recovery-qualified-1440.png`, `witness-recovery-finished-1440.png`, `qnx-disconnected-1440.png` | A QNX commit, witness landmarks, a recorded unknown pose, two qualifying sets, explicit QNX acknowledgement, and disconnected retained data |

The embedded viewer uses Rerun's own panel, point, chart, entity, and timeline implementation. Screenshot differences outside that canvas come from FRAMELOCK-X and the three reused React modules. Rerun's plot and log density leaves less room for labels at narrow mobile widths. Desktop captures expose the full workspace and the native panels can be maximized.

The Wasm payload is 73.8 MB uncompressed, approximately 19.1 MB with gzip. The loopback gateway delivers uncompressed assets. Cold headless Chrome replays took about 6–12 seconds on this Windows host under a software WebGL rasterizer. These runs exercised startup and interactions without measuring hardware GPU throughput or sustained Live latency. The adapter is intended for the existing manual-tick workbench, whose gateway keeps up to 400 recent frames for new Live viewers.

## Regression commands

```powershell
$env:WORKBENCH_URL = 'http://127.0.0.1:8778/'
$env:WORKBENCH_SCREENSHOTS = 'build/real-viewer/screenshots'
node dashboard/test-browser.mjs --rerun --live
& $python dashboard/test-rerun-recording.py dashboard/demo.jsonl build/real-viewer/baseline.rrd build/real-viewer/workbench.rbl
& $python dashboard/test-rerun-recording.py evidence/witness-v1/native-replay.jsonl build/real-viewer/witness.rrd build/real-viewer/witness.rbl
```

The unchanged native test procedures are in [Operational Qualification](PROMPT4_3_OPERATIONAL_QUALIFICATION.md). Standard dashboard browser regressions run with `node dashboard/test-browser.mjs --live --witness --recovery` against a separate session and the gateway started without `--rerun`.

## Validation results

| Check | Result |
| --- | --- |
| Windows GCC, MSVC Release, and MSVC ASan | 12/12 each, 36 total |
| QNX native verifier and ordinary IPC | 66/66 verifier cases and T1–T9. The deterministic replay check matched 32 logical ticks and 70 safety decisions |
| QNX native transaction failures and race regression | 7/7 cases, including the committed command with a lost reply |
| QNX workbench and witness guest suites | PASS, including pose agreement, disconnect, unknown reply reconciliation, freshness, and degenerate witness geometry |
| QNX dedicated guided recovery | PASS on rerun. Initial isolation setup hit guest filesystem allocation failures. The rerun used the unchanged QNX binaries after copying this run’s temporary session data to the host and reclaiming those temporary files |
| Native RRD/RBL cross-check | 24/24 baseline poses and 36/37 witness events with confirmed poses. The remaining witness event is an unknown reply and carries a native clear. The tested RRDs preserved the captured time differences, authoritative pose metadata, and witness sigma in metres |
| Legacy workbench browser | PASS with Live, witness, guided recovery, fallback timeline, and QNX disconnect |
| Native Rerun Live browser | PASS with native event ingestion, authoritative pose agreement, qualifying witness recovery, explicit QNX finish, and disconnected retained data |
| Native Rerun Replay browser | PASS with native canvas Play, elapsed and sequence seeking, source-to-inspector synchronization, unknown reply and later confirmed pose, and binary RRD and RBL export |
| Historical Foxglove source | All three vendored files matched the pinned upstream files byte for byte |
