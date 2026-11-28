# FRAMELOCK-X simulator workbench

The default workbench opens in full-screen Rerun using the included 24-event QNX recording. Follow the [native workbench setup](../docs/FULL_NATIVE_VIEWER_REPORT.md) to build and start it. Open **FRAMELOCK-X Controls** to select a source or run an action in the simulator.

## Legacy dashboard

The previous dashboard, including Experiments, is available at `/legacy/` alongside the native viewer. To run it on its own, start the gateway from the repository root with Python 3.11 or later. Experiments and replay can run without QNX SSH.

```powershell
python dashboard/gateway.py --legacy-only
```

Open [the legacy dashboard](http://127.0.0.1:8765/legacy/). For Live, provision a separate guest session first using the existing QNX SDP, pinned host key and SSH identity from [QNX setup](../docs/QNX_SETUP.md) and the [Prompt 3.2 regression](../docs/PROMPT3_2_QNX_REGRESSION.md). Run these in a second terminal if the HTTP gateway is already open.

```powershell
.\dashboard\build-guest.cmd "$env:USERPROFILE/qnx800" build/prompt4/guest
python dashboard/gateway.py --prepare build/prompt4/guest
```

Select **Live** and use **Run scenario**. A healthy step requests a proposal through the existing sensor and motion clients. After a hold, select **Begin revalidation**, wait for fresh captures, and select **Finish revalidation**. The QNX authority decides if either operation succeeds. To start fresh, stop the existing workbench session before provisioning another with the same session file. Stopping the HTTP gateway leaves the guest simulator processes running. This command stops the workbench session's own processes.

```powershell
python dashboard/gateway.py --stop-session
```

The gateway listens on loopback, uses a fixed action list and serializes requests. It holds up to 400 live frames in memory. **Evidence → Download recording** exports that buffer as JSONL. **Open recording** imports workbench JSONL. Guest logs stay in the private session directory and can grow while idle snapshots are collected. The browser has no pose write or generic shell endpoint.

## Reading the display

- Live shows the current safety snapshot. A failed connection hides the authoritative pose. A lost transaction reply remains unknown until safety supplies a fresh pose and last committed identity.
- Replay uses the recorded pose, observation and decision on the common cursor. Position rings are source-declared one-sigma values. The WORLD and camera origins are anchors from the simulator's registration. The simulator exposes no separate landmark coordinates.
- The spatial map transforms the actual captured CAMERA observation into WORLD. The dashed planned marker is a projection of the submitted local delta from the previous authoritative pose. Safety determines whether it becomes a commit.
- The encoder/optical limit comes from native safety logs. The other position limits are marked with an asterisk when computed from the captured source ages and configured uncertainty rule. They appear only if the computation reproduces the reported native limit.
- Experiments reads the hash-verified archived Prompt 3 holdout CSV. Geometry B scored 1,036/1,056 correct classifications and FRAMELOCK-X scored 1,013/1,056 in that archive. The later recovery and independent evaluations are documented separately in [Prompt 3 recovery](../docs/PROMPT3_RECOVERY.md) and [Prompt 3.1](../docs/PROMPT3_1_ENGINEERING_REPORT.md).

## Guided pass · about 160 seconds

1. Open Replay at the optical registration shift. Compare the violet observation and proposed pose with the teal committed pose. Scrub left to the preceding healthy step, then advance through the hold.
2. Follow the timeline through the new epoch and explicit finish. Open Evidence on a hold and compare the recorded motion result with the safety assessment.
3. Open Experiments. Compare the full holdout, then select `common_mode` and check the invalid commit count for each method.
4. In a fresh Live session, request a healthy step, optical shift, begin and finish revalidation, then another healthy step. Verify that the committed pose changes only on an acknowledged commit. Run the ambiguous multi-fault scenario and inspect its decision.

## Validation

```powershell
node dashboard/test-browser.mjs
node dashboard/test-browser.mjs --live
python dashboard/test-guest.py build/prompt4/guest
```

The browser test uses installed Chrome and Node.js, writes screenshots to `build/prompt4/screenshots`, and checks replay, zoom, navigation, desktop and mobile widths. Use `CHROME_PATH` if Chrome is installed elsewhere. Run `--live` against a fresh workbench session. The guest test provisions a separate private directory and deliberately exercises a lost completion reply and service restart, then stops its own processes.

Design references were used for synchronized inspection, event tools, signal plots, and compact interface hierarchy. [Foxglove](https://foxglove.dev/product/visualization) · [Rerun](https://github.com/rerun-io/rerun) · [Grafana](https://github.com/grafana/grafana) · [Linear](https://linear.app/now/behind-the-latest-design-refresh) · [PlotJuggler](https://github.com/PlotJuggler/PlotJuggler)

## Optional witness session

Build the guest adapter with `dashboard/build-guest.cmd`, then prepare a separate guest session. Open **Open witness replay** to inspect a captured native session, or select **Independent witness v1** in Experiments to read the frozen holdout. The viewport shows native survey landmarks and measured and expected ranges. The inspector reports witness age, residual, limit, and whether the required check blocked the transaction.

Use **Fit landmarks** to inspect the survey, **Focus pose** to return to the committed position, and **Range circles** to compare the recorded and expected distances. **Conditioning** displays the derived geometry metric over the audited box. Open **Landmark residuals** for the recorded signed differences. See the [coverage and availability audit](../docs/PROMPT4_2_COVERAGE_AVAILABILITY.md).

After a hold, use **Begin revalidation** in the inspector. **Collect qualifying sets** acquires up to two separate sets without requesting motion. Once both qualify, select **Request finish**. The inspector shows the QNX acknowledgement before it offers **Request new proposal**. The native recording can be opened through **Open recording** and preserves the recorded recovery state.

```powershell
python dashboard/gateway.py --session build/witness-browser.txt --prepare build/witness-workbench --witness 1
python dashboard/gateway.py --legacy-only --session build/witness-browser.txt --port 8767
```

With that gateway running, use a fresh shell for the browser checks. The test intentionally disconnects its private guest session after the live assertions.

```powershell
$env:WORKBENCH_URL='http://127.0.0.1:8767/'
$env:WORKBENCH_SCREENSHOTS='build/witness-screenshots'
$env:WORKBENCH_TEST_SESSION='build/witness-browser.txt'
node dashboard/test-browser.mjs --live --witness
```
