# FRAMELOCK-X full native Rerun workbench

**PASS.** The full-screen viewer and the isolated legacy dashboard passed their browser suites against the QNX simulator. The native verifier, IPC, and individual race cases passed on the same unchanged QNX sources.

Implementation `f7fc5df` and legacy resize fix `03d7c36` are on `codex/real-viewer-integration`, based on verified commit `2fd34df`. Main remains at `07fd70d`. The tracked QNX source, IPC, verifier, witness code, and frozen experiments match the verified base. The release source ZIP matched its previous SHA-256 `D245A03C5103AB930303F8AC4E444AE3D33A6E72717F260C9937FC5E2ABBCC7F`.

The default route hosts one full-viewport Rerun 0.44.0 WebViewer. Rerun owns the top bar, Blueprint and Sources panels, entity tree, Selection panel, spatial canvas, plots, event views, the time panel, and view maximization and arrangement. The workbench adds a single controls launcher and a dialog. The old dashboard, including experiment comparisons and historical evidence browsing, lives at `/legacy/` with its own HTML, CSS, and JavaScript.

## Run the workbench

From the repository root, with Python 3.11 or newer and Node 20.19+ or 22.12+:

```powershell
python -m venv build/real-viewer/venv
$python = 'build/real-viewer/venv/Scripts/python.exe'
& $python -m pip install -r dashboard/viewer/requirements.txt
Push-Location dashboard/viewer
npm ci
npm run build
Pop-Location
& $python dashboard/gateway.py
```

Open `http://127.0.0.1:8765/`. The captured baseline opens at the optical registration shift. Open **FRAMELOCK-X Controls** to switch to the witness recording, open an existing workbench `.jsonl`/`.ndjson` or Rerun `.rrd`, or follow Live QNX. The two built-in recordings and local recording import work with the gateway running and QNX offline. Save recordings and blueprints through Rerun's own menu.

For Live, prepare an isolated QNX session with the [documented QNX connection](QNX_SETUP.md), then start the gateway against that session. The example enables the existing experimental witness policy at session creation.

```powershell
.\dashboard\build-guest.cmd "$env:USERPROFILE/qnx800" build/full-native/workbench
$session = 'build/full-native/demo.session'
& $python dashboard/gateway.py --prepare build/full-native/workbench --session $session --witness 1
& $python dashboard/gateway.py --session $session
```

Choose **Follow live QNX**. Run a healthy step, inject the optical registration shift or exercise the witness, then request **Begin revalidation**, **Collect qualifying observations**, and **Request explicit finish**. Submit a new proposal after QNX confirms revalidation. The dialog sends the current QNX epoch as an exact decimal string. QNX still decides whether a transaction or finish succeeds. To run solely the legacy interface without building Rerun, use `python dashboard/gateway.py --legacy-only` and open `/legacy/`.

## Native data and layout

The desktop blueprint starts with Rerun's Blueprint and Selection panels expanded. **World XY · metres** is the largest view. Native plots and the event log sit below it. On an initially narrow viewport, Rerun folds the side panels and presents the lower workspace as one full-width tab group. The native top-bar buttons still open all panels. The blueprint is emitted in RRD responses and exported as `.rbl` by the same Python SDK.

World XY includes the committed pose and heading, all three observation positions, the proposed point, observed survey landmarks, and measured range rings when the witness reports disagreement. The committed point carries a label, and the optical label appears when that observation separates far enough to avoid overlapping the pose. Select the other points to inspect their names and metadata. In the event group, **QNX decision** exposes state, native result and observation reasons, pose, exact transaction identifiers, registration, recovery count, and witness state. **Raw frame** exposes the original QNX workbench frame, including per-capture and per-command events. Rerun's Selection panel displays generic component properties. FRAMELOCK-X-specific diagnostic details use the native text views.

The two native timelines use captured relative nanoseconds and event sequence. Live defaults to following the sequence so a QNX status reply can reconcile an unknown outcome even when that reply has no capture timestamp. An unknown transaction clears the committed marker for that event. A lost connection pauses Live following and the launcher marks the recording as disconnected. Historical marks and events remain available. No pose command or simulator calculation runs in the viewer.

## Source and licensing

| Files | Change |
| --- | --- |
| `dashboard/viewer/index.html`, `viewer.css`, `viewer.js` | Full-viewport WebViewer entry, source selection, and isolated controls |
| `dashboard/viewer/package.json`, `package-lock.json`, `vite.config.js` | Pinned Rerun 0.44.0, gzipped Wasm build, removal of React, MUI and Foxglove from the active bundle |
| `dashboard/gateway.py` | Native default and legacy routing, cache and compression headers, exact epoch and observed witness policy for controls |
| `dashboard/rerun_adapter.py` | Native blueprint, decision and raw evidence views, witness range geometry, recording names |
| `dashboard/web/` | Standalone legacy HTML, JavaScript and CSS without the nested viewer |
| `dashboard/test-browser.mjs`, `dashboard/test-rerun.mjs` | Full-screen, native selection and playback, live and archived scenarios, and legacy route tests |

The original historical Foxglove source and its MPL-2.0 notices remain in the source tree. The application bundle imports the official Rerun package. Dependency, MIT and Apache-2.0 notices are linked from the controls. [Upstream Rerun source](https://github.com/rerun-io/rerun) · [Native UI overview](https://rerun.io/docs/viewer/ui/overview) · [WebViewer integration](https://rerun.io/docs/viewer/integrations/embed-web) · [Blueprints](https://rerun.io/docs/viewer/blueprints) · [Native examples](https://rerun.io/examples)

## Screenshots

Captures are under `build/full-native/screenshots/`. The original WebViewer reference and the new default route share the same Rerun toolbar, timeline ruler, native view headers, and window controls. The FRAMELOCK-X blueprint arranges these native regions for QNX spatial data and opens Blueprint and Selection at desktop size. The launcher in the lower-right corner is the only FRAMELOCK-X UI visible when controls are closed.

| Capture | File |
| --- | --- |
| A · Original Rerun 0.44.0 canvas reference from the verified integration | `A-upstream-rerun-0.44.0.png` |
| B · Full-screen default and native selection | `B-default-1440.png`, `B-default-1920.png`, `B-default-390.png`, `B-native-selection-1440.png` |
| C · Live healthy step | `C-live-healthy.png` |
| D · Live fault-induced hold | `D-live-hold.png` |
| E · Witness disagreement and measured ranges | `E-witness-disagreement.png` |
| F · QNX accepted guided recovery | `F-guided-recovery-confirmed.png` |
| G · Native timeline, unknown and later confirmed pose | `G-native-replay.png`, `G-witness-unknown.png`, `G-witness-next-confirmed.png` |
| H · Controls open | `H-controls-open.png`, `H-controls-open-390.png` |
| I · Controls closed and disconnected state | `I-controls-closed.png`, `I-live-disconnected.png` |

## Transfer and startup

The gateway serves a 19,096,709-byte gzip representation for clients that accept it and retains the uncompressed 73,813,539-byte Wasm for clients that prefer identity. The compressed transfer saves approximately 74%. Versioned Wasm and JS assets receive an immutable cache policy. HTML, entry JavaScript, and session data refresh normally. Rerun's real loader uses the uncompressed byte count from the `rerun-final-length` response header. The canvas resizes with the viewport. This build uses WebGL, which uses browser hardware acceleration when available. Validation uses Chrome's software WebGL renderer. The timings characterize local startup and do not isolate GPU performance.

The final browser run opened the first Replay in 6.5 seconds and reloaded it with the cached assets at mobile width in 5.0 seconds. Across other runs local clock times varied with concurrent load. Rerun groups JavaScript-channel recordings under the upstream Sources heading **Live**, including completed channel imports. The recording names and the FRAMELOCK-X Controls source label identify QNX live ingestion and recorded Replay separately.

## Verification

| Check | Result |
| --- | --- |
| Windows GCC, MSVC and ASan | 36/36 tests, 12 in each configuration |
| Native QNX verifier and ordinary IPC | 66/66 verifier tests and T1–T9. Deterministic replay matched 32 logical ticks and 70 decisions |
| Native QNX transaction races | 7/7 case checks. The ordinary launcher ran the first five. The guest ran the final two separately using the same trial function and hash-verified binaries after the single batch hit the filesystem allocation limit |
| Full-screen Chrome workbench | PASS at 1440×900, 1920×1080, and 390×844. Verified the default canvas bounds and absence of legacy DOM and assets, clicked the native Blueprint panel and verified native Selection, then played and sought using Rerun time controls |
| `/legacy/` browser regression | PASS through replay, desktop and mobile resizing, evidence and experiments, live pose matching, witness, stale-epoch finish rejection, guided recovery, and disconnection. The rerun validated the independent resize handler and recovery-button state during the heartbeat |
| Native RRD/RBL exports | All 24 baseline poses, 36 confirmed witness poses, and all 10 browser-exported Live poses matched QNX. The remaining witness event carries an unknown result and clears the authoritative point. Capture deltas and measured witness sigma matched the source files |
| Live QNX workflow | PASS. Healthy and post-recovery proposals committed. Registration shift and witness disagreement held motion. The QNX finish reply accepted recovery without moving the pose. The disconnect paused Rerun and disabled operations |
| Wasm transfer | PASS for gzip, identity, and `gzip;q=0`. The gateway returned the exact compressed and original lengths and an immutable cache policy for the versioned asset |

An initial simulator run could not allocate QNX files and returned `BAD_INPUT` when staging a pose. The successful browser run used a fresh session after archiving this run's temporary guest files and flushing the filesystem. Failed runs are preserved under `build/full-native/guest-sessions/`. The successful browser, ordinary IPC, and split race logs are `browser-pass.log`, `qnx-final-check.log`, and `race-split-check.log`, under `build/full-native/`.

In the successful full-screen Live capture the first command committed `(0.004, 0.001, 0.002)` in metres, metres, and radians. Both holds and both recovery acknowledgements left those values fixed. The separately submitted final proposal committed `(0.007997992001, 0.002007997995, 0.004)`. The RRD, RBL, and source frames are `browser-live.rrd`, `browser-live.rbl`, and `browser-live.jsonl` in the screenshots directory.
