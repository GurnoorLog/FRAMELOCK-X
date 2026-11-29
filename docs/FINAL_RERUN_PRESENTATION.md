# FRAMELOCK-X final Rerun presentation

**PASS** for the native workbench presentation, recorded fault demo, and QNX simulator validation.

The demonstration uses the full-screen Rerun 0.44.0 WebViewer on `/`. Its Blueprint, Selection, spatial views, plot, event table, and timeline remain native. The **FRAMELOCK-X Controls** launcher identifies the active recording and opens the existing authenticated simulator controls. The QNX safety service remains the only authority that commits simulated positions.

Presentation source commit `1258a5b` on `codex/real-viewer-integration`, based on `576c931`. The checked-in QNX implementation, host and guest test sources, and frozen evidence match the base. The release source ZIP still has SHA-256 `D245A03C5103AB930303F8AC4E444AE3D33A6E72717F260C9937FC5E2ABBCC7F`.

## Reproduce the demonstration

From a clean checkout on `codex/real-viewer-integration`, install the pinned renderer and SDK and build the browser assets. Python 3.11+ and Node.js 20.19+ or 22.12+ are required.

```powershell
python -m venv build/real-viewer/venv
$python = 'build/real-viewer/venv/Scripts/python.exe'
& $python -m pip install -r dashboard/viewer/requirements.txt
Push-Location dashboard/viewer
npm ci
npm run build
Pop-Location
New-Item -ItemType Directory -Force build/final-rerun | Out-Null
& $python dashboard/rerun_adapter.py dashboard/demo.jsonl build/final-rerun/demo.rrd build/final-rerun/demo.rbl --demo
& $python dashboard/gateway.py
```

Open `http://127.0.0.1:8765/` for the full baseline replay. It pauses at QNX event **6**, **+5.427647011 s** into the original capture, when the optical registration shift raised an ambiguous HOLD. The red-orange marker identifies the rejected proposal. The mint line shows recorded committed history leading to the held pose. The violet line in the spatial view links measurements whose separation exceeds the corresponding threshold. Select a point or line for its values. Use the native **QNX decision** and **Raw frame** tabs for the verifier's reason, native transaction result, exact identities, registration, and original samples.

At that event the encoder–optical separation was **0.202511063 m** against a recorded **0.035145756 m** limit. QNX held the committed position at **(0.023969560303 m, 0.006119888801 m)** with heading **0.012 rad**. The verifier reported `AMBIGUOUS` and the transaction returned `RECOVERY_REQUIRED`.

**Saved demo.** Open `demo.rrd` using the workbench's file picker or Rerun 0.44.0. It carries the saved presentation blueprint and starts with original event 6. It retains the six preceding confirmed positions as trajectory evidence and preserves subsequent original events, sequence numbers, and relative timestamps. `demo.rbl` provides the same layout separately. A standalone `.rbl` carries layout and timeline settings. The paired RRD supplies the fault and starts the recording at that event.

For live steps, prepare an isolated VM session using the [QNX setup](QNX_SETUP.md) and [native workbench instructions](FULL_NATIVE_VIEWER_REPORT.md). Add `--witness 1` when preparing the guest to enable the existing experimental witness policy. Select **Follow live QNX** in Controls. Show a healthy commit and then run **Inject optical registration shift** or **Exercise experimental witness**. Request revalidation, collect the two qualifying sets, and request explicit finish. Submit a separate new proposal after QNX confirms finish.

## Data in Rerun

| Rerun entity or view | QNX evidence and interpretation |
| --- | --- |
| `/world/committed`, `/world/heading` | QNX-confirmed position in metres and heading in radians. An unknown or unavailable result clears current pose and heading |
| `/world/trajectory` | Confirmed position samples, in measured commit order. Lines connect recorded endpoints for orientation. A break separates unknown replies and authority changes, and the viewer keeps at most 400 entries |
| `/world/observation/0`, `/1`, `/2` | Encoder, registered optical, and reference estimates with source, timing, validity, and uncertainty metadata |
| `/world/proposal`, `/world/rejected` | A proposal captured by the existing gateway. Known rejected proposals use a separate marker. An unresolved reply keeps its unknown outcome metadata |
| `/world/disagreement` | Lines between valid observed positions for pairs that exceed the matching native or verified derived position threshold. Fault attribution remains the original verifier result |
| `/world/witness`, `/world/witness_ranges` | Surveyed landmark locations and measured range circles on disagreement. Associated data carries measured and expected ranges and uncertainty |
| `/world/axes`, `/residuals` | Local coordinate axes and position residuals in metres. Pair colours are shared by the 2D lines and the plot |
| `/events/milestones`, `/events/native` | Human-readable events derived from QNX outcomes and the lower-level evidence. The Events view gives the message and native clock columns more room |
| `/diagnostics/decision`, `/diagnostics/raw_frame` | Timeline-indexed decision fields and original QNX workbench JSON, including exact transaction IDs and the capture records behind each result |

The event labels distinguish a healthy commit, optical registration shift, witness disagreement, rejected proposal, revalidation start, two qualifying sets, explicit finish, a new commit, an unknown reply, and authority reconciliation. “Two qualifying evidence sets” comes from the native recovery count. “New motion committed” requires a QNX-confirmed motion after finish in the same instance and epoch. `QNX elapsed` uses the capture clocks. `QNX event` also includes events that have no measurement timestamp, such as a restart acknowledgement.

The desktop blueprint gives about two-thirds of the central viewport to World XY and more width to the event table than the residual plot in the lower workspace. Native Blueprint and Selection open by default. The compact layout uses native view tabs and starts with both side panels collapsed. The compact layout is chosen when loading a recording.

## Source clarity and controls

The Python SDK provides native store names **Live QNX**, **Replay QNX · Baseline**, and **Replay QNX · Witness**. The old upstream Sources group label **Live** is a category for JavaScript channels. A store keeps its explicit name inside that group. The launcher and dialog also identify Replay, Live, a disconnected retained recording, and a different recording opened through Rerun. The controls show current QNX connectivity and the observed witness policy. Requests keep the loopback session token and exact epoch header. [Rerun blueprint API](https://rerun.io/docs/viewer/blueprints) · [Native timeline](https://rerun.io/docs/viewer/ui/timeline) · [Native event table](https://rerun.io/docs/viewer/view-types/text-log)

## Screenshots and checks

| View | Capture under `build/final-rerun/` |
| --- | --- |
| Desktop at 1440×900 and 1920×1080, mobile at 390×844 | `replay/B-default-1440.png`, `replay/B-default-1920.png`, `replay/B-default-390.png` |
| Native Selection and compact controls | `replay/B-native-selection-1440.png`, `replay/H-controls-open.png`, `replay/H-controls-open-390.png` |
| Saved demo at the recorded fault | `replay/J-saved-fault-demo.png` |
| Recorded unknown reply and subsequent confirmed pose | `replay/G-witness-unknown.png`, `replay/G-witness-next-confirmed.png` |
| Live healthy step, HOLD, witness disagreement, recovery, and disconnect | `live/C-live-healthy.png`, `live/D-live-hold.png`, `live/E-witness-disagreement.png`, `live/F-guided-recovery-confirmed.png`, `live/I-live-disconnected.png` |
| Hardware WebGL | `hardware/browser-driver-selected.png` |

| Verification | Result |
| --- | --- |
| Chrome with QNX offline | Passed native startup, hierarchy and Selection, timeline playback and seeking, source changes, desktop and mobile layout, unknown reply, and file-picker opening the saved demo at the fault |
| Chrome against live QNX | Passed healthy commit, fault-induced HOLD, witness disagreement, both qualifying sets, explicit finish, a separately committed proposal, and disconnect. The browser-exported RRD matched all 10 live result frames including trajectory and captured timing |
| Export fidelity | Independent RRD decoding matched all 24 baseline poses, 36 of 37 witness frames with confirmed poses, and all 18 demo poses. The one witness frame with an unknown reply has a cleared pose and heading. Confirmed trajectory vertices, capture deltas, event text, and witness sigma matched the evidence |
| Windows original tests | 36/36 across GCC, MSVC, and ASan |
| QNX original tests | 66/66 verifier cases and T1–T9. T9 matched 32 logical ticks and 70 decisions. All seven native race assertions passed. The first three came from the original serial run. The next four used the same trials and hash-verified binaries in two smaller groups after guest policy-file initialization failed under allocation pressure |

One intermediate Live refresh received QNX `BAD_INPUT` when pose staging encountered allocation pressure. The recovery used a fresh session after archiving this run's temporary data. Logs and archived session files are under `build/final-rerun/`.

### Browser performance

Dedicated Chrome performance probes measured **4.82 s** to ready with cold software WebGL assets and **3.60 s** on cached hardware WebGL using ANGLE D3D11 on the NVIDIA GeForce RTX 4070 Laptop GPU. The final cached software Replay run took **5.03 s** on desktop and **5.43 s** at mobile width. The cold Wasm response transferred about **19.10 MB**, with **73.81 MB** decoded. The cached runs recorded zero network transfer for the Wasm resource. The immutable caching and compressed asset paths remain in place.

Chrome reported approximately **6.33 MB** of JavaScript heap in the final software desktop sample and **5.96 MB** in the hardware sample. Aggregate renderer private memory was about **353 MB** across three renderer processes for the software run and **476 MB** across six for the hardware run. These snapshots cover process-level browser memory. See the metrics JSON under `replay/` and `hardware/` for process counts and working sets. The Rerun toolbar's optional latency badge reflects viewer channel or recording timing. The timings and memory values describe the Windows browser.

### Remaining limits

The default camera is fitted to evidence around the first optical fault. Use native zoom or reset for other excursions and survey ranges. Nearby observations and rejected targets can share screen pixels, so Rerun's Selection and QNX decision view carry the exact values. Connected trajectory segments are history aids and show only confirmed endpoints. Hardware results cover the available Windows Chrome workstation. QNX authority code and policies, main `07fd70d`, the existing release ZIP, and frozen evidence are unchanged.

To repeat browser checks, set `WORKBENCH_URL` to the gateway URL and `WORKBENCH_SCREENSHOTS` to an output directory. `WORKBENCH_DEMO_RRD` points to the saved demo. Run `node dashboard/test-browser.mjs --rerun` for Replay. Add `--live` for the connected witness-enabled VM or `--hardware` for the ordinary Chrome driver probe. `WORKBENCH_TEST_SESSION` lets the Live test stop only its own guest session to test disconnection. The pose export checker compares RRD, RBL, and source JSONL using `dashboard/test-rerun-recording.py`. See [Operational Qualification](PROMPT4_3_OPERATIONAL_QUALIFICATION.md) for the native procedures.

## Release packaging

1. Create a new package from the verified feature commit and preserve the existing release ZIP. Use `git archive` into a new output path for the tracked source and frozen public evidence. Include the upstream notices and Rerun licenses already in the source tree.
2. Include the `demo.rrd` and `demo.rbl` produced together above. For an offline browser build, include `build/real-viewer/web/` with the versioned loader, compressed and uncompressed Wasm files, and `dependency-licenses.md` in that same relative location. A source-only package can rebuild these files from the pinned lockfile.
3. Publish SHA-256 values for the new source archive, the two demo artifacts, and any optional asset archive. Keep the QNX SDP, VM disks, SSH keys, known-hosts files, active sessions, and local build environment out of the release. Recipients should provision their own QNX installation using the repository instructions.
4. Verify the archive in a clean copy. Start Replay with QNX offline, open the packaged recording at the recorded fault, and check that `/legacy/` and third-party notices resolve. Use an isolated QNX VM for a Live demo.

The checked demonstration artifacts in `build/final-rerun/` have these SHA-256 values. Rerun assigns recording identities during export, so a fresh export can have a different binary checksum while preserving the same events.

| Artifact | SHA-256 |
| --- | --- |
| `demo.rrd` | `08CC905E2FF6085ED1675977A0859EEBA51089882ABBC778602982910F4316E7` |
| `demo.rbl` | `6114033835A866335F535790A3D4794DEC2ABF6FCDD257A8CC05C70E4F4E7122` |
