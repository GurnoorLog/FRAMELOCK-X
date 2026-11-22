# Verification plan

## Prompt 0

Run `ctest --output-on-failure` with strict warnings treated as errors on a native Windows compiler. Repeat with instrumentation where the toolchain provides a working runtime. Tests use explicit checks so Release builds exercise the same assertions.

| CTest case | Assertions |
|---|---|
| `se2.identity` | Origin transform preserves a point, including in-place output |
| `se2.translation` | Both translation components are applied |
| `se2.rotation` | A quarter turn uses the positive counterclockwise convention |
| `se2.composition` | Explicit translation/heading, sequential equivalence and operand order |
| `se2.inverse` | A rotated and translated pose round-trips and composes with its inverse to identity |
| `se2.angles` | Half-open angle interval, negative turns and large finite inputs |
| `se2.nonfinite` | NaN and both infinities in coordinates and heading fail without modifying outputs |
| `se2.overflow` | Unrepresentable translations and inverse fail without modifying outputs |
| `se2.null_output` | Checked APIs reject missing output pointers |

For the QNX compiler checkpoint, require the QNX target guard, `gcc_ntox86_64` and an ELF64 x86-64 executable with the QNX interpreter. A host compile of `qnx/hello.c` must fail at the target guard. For the guest checkpoint, require guest-reported QNX OS 8.0 and x86-64, transfer of the verified executable, exact smoke message and exit code 0. Preserve distinct host, cross-build and guest evidence.

## Prompt 1 portable verification

CTest runs the original nine SE(2) checks, the named verifier cases in `verifier.core`, and two replay integration tests. `replay.deterministic` runs the same fixture twice, checks byte equality, validates the reason and ALLOW/HOLD for all eleven JSON events, and checks the optical outlier's measured residual, tolerance and age. `replay.malformed` checks that an overflowing timestamp and a duplicate config key each return exit 2, write stderr and produce zero JSON rows. The verifier executable prints an individual result per case and returns nonzero if any fail.

The portable checks cover geometry and branch-cut behavior, independent noise, three outlier hypotheses, ambiguous edge patterns, missing and frozen sources, temporal arithmetic, epochs and restarts, reference fits, uncertainty, latched recovery, and exact single-use command grants. The named correlated-error cases assert the expected observational limitations.

Build clean Release trees with MinGW GCC, MSVC, and MSVC ASan. Cross-build the same verifier test executable for QNX x86-64 and run it in the existing guest where available. See [STATUS.md](STATUS.md) for measured results.

## Native QNX IPC

Deploy [qnx-e2e.sh](../tests/qnx-e2e.sh) with all four QNX IPC executables. The script runs Prompt 0 and Prompt 1 guest regressions, launches clean seed-731 runs in private directories, uses independent CLI queries and captures `pidin` process names and states. The Windows checker validates both complete guest traces without simulating native IPC.

| Test | Guest stimulus and validation |
|---|---|
| T1 | Two healthy ticks. Verify two exact local-frame increments and a matching safety consumption for each |
| T2 | Optical 0.2 m shift and two more ticks. Verify ambiguity, optical-pair disagreement and numerically stationary pose |
| T3 | Begin next epoch, check early finish at one set, explicitly finish at two, reject previous exact command, move with a new one |
| T4 | Sample three nonagreeing observations and then omit the reference. Confirm explicit reasons and unchanged pose in both cases |
| T5 | SIGSTOP safety and test timeout; then SIGKILL the launched safety process. Confirm continuing motion requests report failures and hold the last pose |
| T6 | Send short, wrong-version, and wrong-length packets to safety, and try a direct step from the CLI. Verify native errors, surviving INIT service, and origin pose |
| T7 | Retry the exact just-consumed request, send an expired command with fresh evidence, and let verification expire. None can advance. Verify earlier-epoch replay in T3 |
| T8 | Restart safety with the same private epoch ledger. Confirm new identity, old-command rejection, INIT despite healthy input, then explicit recovery and renewed movement |
| T9 | Repeat the scenario from fresh processes with the same seed and compare logical decisions and numeric poses after removing PIDs, epoch block bases and wall durations |

The Prompt 3.3 race harness separately injects service exits before receipt, after receipt, after the authoritative commit but before reply, and after a completed reply. It also stalls a received request until the client times out, supplies stale acquisition and malformed floats, and restarts the service in the same private directory for reconciliation. The checker compares the authoritative commit log, exact transaction identities, unavailable or unknown client response, persisted pose and restart recovery. The historical race checker path remains available for pre-transaction transcripts.

## Experimental tests

Inject a deterministic clock on the host and use guest monotonic time for native integration. Fix seeds and fixture parameters, verify captured and delivered event order, and keep truth in the evaluation harness. Assert expected safety state, reason, hypothesis and exact motion authorization. Verify deterministic replay and malformed IPC rejection, including length, version, enums, clock domain, epoch, stale and expired grants, nonfinite fields, duplicate, out-of-order or exhausted sequences, and session restarts.

| Scenario | Expected property |
|---|---|
| Healthy and mild bounded noise | Qualify all three sources. Advance only with matching unexpired grants. Measure false holds |
| Tracker registration displaced | Hold with conditional B isolation when A and C agree independently |
| Encoder or anchored-reference bias | Hold with conditional source isolation when the remaining evidence suffices |
| Occlusion or degenerate marker geometry | Hold for invalid or insufficient evidence |
| Fresh delivery of stale capture, stopped stream, future capture | Hold and explain the time or availability failure |
| Epoch restart or replay from a closed session | Reject prior observations and motion grants. Resume only after explicit new-epoch revalidation |
| Two-channel conflicting evidence | Hold ambiguous. Include correlated cases where the evidence could misidentify an outlier |
| Correlated all-stream offset | Exhibit a miss when the offset is indistinguishable under the model |
| Native safety process loss, blocked IPC and delayed reply | No motion on timeout, invalid reply or service loss. No cross-epoch authorization after restart |
| Disconnected dashboard or gateway | QNX continues verification and motion gating. UI marks the connection state |

Run the native end-to-end sequence in the guest, from healthy motion through drift, hold and frozen pose, then revalidation and safe resume. Repeat with service termination during motion and stale authorization replay. Check that no external telemetry client can directly change virtual position or force ALLOW.

## Evaluation protocol

Implement independent baselines for process heartbeat/last arrival and fixed registration disagreement. Supply the same streams, seeds, declared registration, timeline, and proposals to the baselines and verifier. Tune healthy tolerances on separate fixtures and document them before evaluating held-out scenarios. Apply consistent evaluation definitions with per-scenario labels for the observable fault state and truth labels for whether granting motion is appropriate.

Report counts and denominators for true and false detections, misses, false alarms or holds, authorizations under invalid truth, state transitions, and recovery success. Report timings with sample counts and environment labels only when publication is permitted. Separate acquisition-to-decision from fault-to-detection latency, count censored misses separately, and preserve trial spread and VM limitations. Guest results establish functional behavior in that environment and provide no physical worst-case latency bound.

## Witness regression

Run `python tests/check_witness.py <framelock_replay.exe>` against each host build. Freeze and replay the independent seeded campaign twice with `tools/witness_experiment.py`. Compare the two runs byte for byte and regenerate the legacy control separately. Execute the original QNX integration and race scripts, then `python dashboard/test-witness-guest.py <guest-build-directory> <evidence-output.jsonl>` using the documented SSH session. Run the browser suite with `--live --witness` against its own prepared guest. See the [witness report](PROMPT4_1_WITNESS_REPORT.md) for results and commands.
