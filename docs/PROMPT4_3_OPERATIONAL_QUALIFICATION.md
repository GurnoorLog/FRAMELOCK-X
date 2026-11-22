# Prompt 4.3 operational qualification and native recovery

**Prompt 4.3 PASS for the audit and workflow. Keep the independent witness experimental and opt-in.** The guided workflow preserves explicit finish and native motion authority. The current survey and gate failed the provisional 10 mm virtual placement target. The guided schedule recovered more scripted windows with the same detection and invalid-commit counts.

The initial checkout was clean at `abc9f45` on `feature/independent-spatial-witness`. The baseline QNX verifier, survey, registration, command freshness and durable commit mechanisms retain their behavior. The new workflow uses the existing IPC envelope and extends only sensor control actions. The verified release remains `07fd70d` with source ZIP SHA-256 `d245a03c5103ab930303f8ac4e444ae3d33a6e72717f260c9937fc5e2abbcc7f`. The Prompt 4.1 and 4.2 reports, archived benchmarks, and witness-v1/v2 evidence remain intact.

## Provisional operating requirements

The use case is an offline virtual positioning robot within a 200 mm square around the world origin. As a development use case, assume a 42 mm effective body in a 62 mm circular fixture. Center tolerance is therefore (62 − 42)/2 = **10 mm radial translation error**. These dimensions define an experimental task without a physical device or medtech requirement.

| Requirement | Provisional target or status | Basis and observed limit |
| --- | --- | --- |
| Operating region | World X and Y each in [−0.10, +0.10] m | Bounds the audited positioning task. Native runtime does not enforce this box. |
| Translation error | 10 mm radial | Virtual fixture clearance. The witness missed all nominal 20 mm common shifts, twice the provisional tolerance. |
| Spatial conditioning | Rank 2 and local inverse gain at most 4 mm per normalized unit | Allocates 4 mm of the design budget to a local perturbation of unit weighted norm. The measured worst sampled gain was 3.81 mm. This is a linear allocation, with actual global error unestablished. |
| Freshness | Design target 10 ms age per primary or witness observation | 0.2 m/s gives 2 mm motion allowance per stream, up to 4 mm combined, leaving 2 mm after the geometry allocation for systematic effects. The native policy still uses 150 ms capture TTL and 20 ms decision lifetime. The design target is stricter and remains unqualified. |
| Witness uncertainty | Declared 4 mm range scale, independent nominal additive perturbations up to ±6 mm | Synthetic transducer configuration. The stress sweep doubles the perturbation to ±12 mm without retuning the declared scale, to test uncertainty underestimation. |
| Invalid commits | Zero permitted for out-of-tolerance translation in the qualification suite. Deployment rate **UNESTABLISHED** | A fixture-contact error is disallowed by this virtual task. No fault incidence, validated independence or probabilistic risk budget is available. |
| Valid-attempt hold rate | Zero in healthy development cases. Mixed-operation target **UNESTABLISHED** | Fault duty cycle, recovery staffing, and expected availability are unspecified. Holdout proportions are for its scripted mixture. |
| Revalidation delay | Two fresh samples and explicit finish. Maximum operator-to-recovery delay **UNESTABLISHED** | At the offline 50 ms cadence, qualification can finish on the next tick after begin/first sample. Native command and operator timing has no validated bound. |

The 4 mm scale and local budget do not prove that all measurement errors are within the nominal bound. Heading remains unobservable. A common translation of every primary source and the witness can remain consistent. No claims are made about operation outside the simulator or under a physical fault distribution.

## Current survey and directional coverage

The three unchanged landmarks are (−0.60, −0.38), (0.75, −0.31), and (−0.16, 0.83) m. The weighted position Jacobian has rows $(p-a_i)^\mathsf{T}/(\sigma_i\|p-a_i\|_2)$. The smallest singular value is the local weakest normalized measurement response per metre. Its right singular vector gives the weakest axis up to sign. The heading derivative is zero. The [Prompt 4.2 full grid](../evidence/witness-v2/coverage.png) sampled 1,681 positions in the proposed box, all rank 2, with worst $s_{\min}$ of 262.43/m, $\kappa$ of 1.312 and inverse gain of 3.81 mm at (0.10, −0.10) m. At the origin these are 292.06/m, 1.095 and 3.42 mm. The weakest axes are 70.02° at the origin and 74.33° at the worst sampled point, measured counterclockwise from +X modulo 180°. Local conditioning and range gate sensitivity measure different properties.

The independent directional sweep applies exact nonlinear ranges with the current residual criterion of **35.2 mm** at fixed 8 ms ages. It samples 25 positions on a 50 mm grid, eight translation directions, eight amplitudes, six held-out noise seeds and three declared noise profiles. The runtime compares each absolute range residual against the bound. The sweep computes that spatial check separately from application transactions. The paired experiment below exercises the actual C replay, including timing and latching.

| Common translation | Zero noise | Nominal | Doubled witness noise |
| --- | ---: | ---: | ---: |
| 0 mm | 0/1,200 | 0/1,200 | 0/1,200 |
| 10 mm | 0/1,200 | 0/1,200 | 0/1,200 |
| 20 mm | 0/1,200 | 0/1,200 | 0/1,200 |
| 25 mm | 0/1,200 | 0/1,200 | 44/1,200 |
| 30 mm | 0/1,200 | 8/1,200 | 246/1,200 |
| 40 mm | 1,116/1,200 | 942/1,200 | 812/1,200 |
| 50 mm | 1,200/1,200 | 1,200/1,200 | 1,198/1,200 |
| 60 mm | 1,200/1,200 | 1,200/1,200 | 1,200/1,200 |

At 30 mm, all eight nominal detections occurred in the 180° direction. At 40 mm, detections by direction (0°, 45°, 90°, 135°, 180°, 225°, 270°, 315°) were **106, 95, 103, 123, 148, 125, 149, 93** out of 150 each. In particular, the `+X/−Y` direction missed 57 of 150 at that magnitude. Sparse placement samples, correlated trial realizations, and a deterministic noise model limit inference beyond these trials.

The reverse triangle inequality bounds any noiseless single range change by the size of the translation. At the tested ages a noiseless shift at or below 35.2 mm cannot cross the range gate. Encoder noise bounded by ±2 mm per axis and range noise bounded by ±6 mm can add at most $2\sqrt{2}+6$ mm to each residual. In the nominal fixture, even the combined perturbation cannot push a 25 mm shift beyond the gate. Near the threshold, injected noise can either cause a detection or mask it.

## Native recovery design

1. **Begin revalidation** opens a new registration epoch through QNX. The operator sees the returned epoch and current recovery count.
2. **Collect qualifying sets** requests up to two independent native acquisitions. The sensor obtains new capture timestamps, sequence numbers and noise draws. The bounded loop stops on a nonqualifying result. While the guided count is below two, the workbench adapter leaves background refresh disabled.
3. **Request finish** is a separate operator action, offered after both sets qualify. The four guided browser actions carry the epoch rendered on their button. The native sensor checks that value against the current QNX epoch before forwarding a request. A superseded workflow request cannot act on a newer epoch. The existing native finish path refreshes evidence before requesting safety finish. Once qualified, background sample-only refresh can keep evidence fresh during operator delay. Expired or contradictory input cannot pass by timeout.
4. The inspector reports a pending client request separately from a QNX acknowledgement, and offers **Request new proposal** only after a recorded QNX finish acceptance. The new proposal still requires fresh observations and a native grant consumed exactly once. Collection and finish never call the motion process.

The workbench continues to expose the earlier manual actions. The new recovery inspector uses live QNX status or recorded QNX events with epoch and instance identity. In Replay it shows the captured outcome. A disconnected session displays unavailable authority and cannot send recovery actions.

## Newly frozen paired workflow comparison

Development used seeds 6673 and 6947. Holdout used 7013, 7253, 7507, 7753, 8011 and 8273, with 13 paired eight-tick cases per seed. The [manifest](../evidence/witness-v3/freeze.json) fixes the replay executable, thresholds, scenario generator, signs and magnitudes, and scored finish schedules. The existing operator schedule models one extra 50 ms tick before requesting finish. The guided schedule requests it after the second qualifying set, one tick after begin. Both receive the same observations, packet failures, commanded motion, and timestamps. Geometry B receives the same witness packets and matched explicit finish semantics. These schedules are modeled operator behavior, distinct from measured SSH/UI wall times.

| Metric | Original | Strict witness, current schedule | Strict witness, guided schedule | Geometry B, matched guided |
| --- | ---: | ---: | ---: | ---: |
| Invalid commits / 108 | 90 | 54 | 54 | 54 |
| Valid holds / 516 | 138 | 201 | 153 | 153 |
| Fault episodes detected / 36 | 6 | 19 | 19 | 19 |
| Correct direct classifications / 624 | 408 | 486 | 486 | 486 |
| Direct false holds / 516 | 0 | 18 | 18 | 18 |
| Witness availability holds / 516 | 0 | 66 | 66 | 66 |
| Recovery-policy holds / 516 | 12 | 117 | 69 | 69 |
| Premature resumes / 48 windows | 0 | 0 | 0 | 0 |
| Explicit completions / 48 windows | 6 | 42 | 48 | 48 |
| Failed finish attempts / 48 | 42 | 6 | 0 | 0 |
| First eligible committed proposal after begin, successful windows | 2 ticks | 2 ticks | 1 tick | 1 tick |

The six misses in the slower workflow are first recovery windows in the repeated-dropout scenario. The next dropout occurs on the scheduled finish tick. The guided schedule reaches explicit finish one tick before that dropout and invalidates that authorization on the later loss. There were 48 fewer valid holds and no detection gain. The original matched arm receives the same requested epoch changes. Many of those requests are unnecessary under its three-source sensor model and produce epoch holds. The in-service controls are never entitled to resume merely because the scheduled time elapsed.

Two complete runs had identical directional rows, cases, per-episode scores and tick traces. In each witness arm, the 54 invalid commits were 18 shared heading errors, 18 coherent translations of all primary sources and the witness, 17 of the 18 30 mm near-threshold shifts, and one of the 18 43 mm shifts. All three witness arms caught all 18 large shared translations. See the [episode-level evidence](../evidence/witness-v3/episodes.csv).

## Native timing and regression

Fresh QNX 8.0 x86-64 deployment passed smoke, 66/66 portable verifier cases, native IPC T1–T9, and all seven interruption cases. Native replay reproduced 32 logical ticks and 70 decisions. The original workbench guest and witness end-to-end suites also passed. The guided suite passed 14 cases. Its [native trace](../evidence/witness-v3/native-recovery.jsonl) records primary and range capture times, witness sequence and calibration, safety decision times, status transitions, and authoritative pose. The host checked ordinary and race deployment hashes for all seven uploaded files, and the private workbench verified all four files before starting. The [verification manifest](../evidence/witness-v3/verification.json) records these digests and the archived evidence hashes.

| Native case | Observed behavior |
| --- | --- |
| Immediate workflow | QNX accepted finish 2,091.45 ms after begin, with unchanged pose until the next proposal. |
| Delayed operator finish | A deliberate 350 ms operator wait preceded finish. QNX accepted 2,916.42 ms after begin using refreshed evidence. |
| Finish with only one set | QNX rejected with `RECOVERY_PENDING` at 1,118.59 ms after begin and accepted at 2,055.57 ms after the second set. An initial test-harness attempt used separate log collection between commands and exceeded TTL. QNX returned `STALE`. The final pending-state trial ran the transitions in one guest command. |
| Delayed second packet | QNX accepted the second set at 57.09 ms acquisition age. This exceeds the provisional 10 ms target and remains inside the configured native window for this consistent batch. |
| Missing, stale, duplicate, wrong calibration, wrong epoch, and disagreement | Each fault latched a hold and reset the qualifying count. The next finish was rejected with `RECOVERY_REQUIRED`, and a fresh epoch and two qualifying sets were needed to recover. Duplicate evidence was rejected as `SEQUENCE`. |
| Superseded operator epoch | Begin, collect, finish, and guided proposal requests for the older epoch were rejected as `EPOCH` without forwarding an acquisition, finish, or authorization. The current recovery still required its own finish. |
| Lost post-commit reply and service restart | The client held the last confirmed pose at (0.047863957914 m, 0.012526964795 m, 0.024 rad) while the outcome was unknown. Restart reconciled the persisted committed pose at (0.051838808274 m, 0.013622667593 m, 0.026 rad). |
| Client disconnect and reconnect | The reconnecting client observed the same authoritative pose and two qualified sets. An explicit finish and a separate proposal followed. |
| Restart during qualification | The new service instance started with zero qualifying sets and unchanged pose. An old finish could not cross the instance and epoch boundary. |

The trace contains 14 safety finish acceptances and seven safety finish rejections. Three additional finish requests failed the epoch check before reaching safety. The 12 two-capture requests had inter-capture gaps of 8.13–20.05 ms. Begin to accepted finish ranged from 2.06 to 7.56 seconds with a 2.40 second median, including host/SSH time, scripted waits, and superseded requests. These observations do not establish a hypervisor or service timing bound. Guided collection and finish never changed the committed pose.

Windows MinGW, MSVC, and MSVC AddressSanitizer each passed 12/12 CTest cases and the portable witness boundary suite. Chrome passed live qualification, stale-epoch rejection, explicit finish, separate motion proposals, authoritative pose agreement, archive playback, disconnect behavior, and the desktop and mobile layout checks.

![Live qualification awaiting explicit finish](../evidence/witness-v3/recovery-qualified.png)

[Live accepted finish](../evidence/witness-v3/recovery-finished.png) · [Mobile replay of the accepted QNX finish](../evidence/witness-v3/recovery-replay-mobile.png)

## Reproduction

Run from the repository root. Use a new output directory and freeze filename for each fresh run. The archived manifest pins the original executable bytes and the source of the offline scorer. If the replay is rebuilt differently, generate a new manifest and compare outputs.

```powershell
$cli = 'build/prompt4_1/gcc/framelock_replay.exe'
$out = 'build/prompt4_3-repro'
New-Item -ItemType Directory -Force $out
python -m tools.qualification_experiment dev --cli $cli --freeze "$out/freeze.json" --output "$out/dev"
python -m tools.qualification_experiment freeze --cli $cli --freeze "$out/freeze.json" --output "$out/dev"
python -m tools.qualification_experiment holdout --cli $cli --freeze "$out/freeze.json" --output "$out/a"
python -m tools.qualification_experiment holdout --cli $cli --freeze "$out/freeze.json" --output "$out/b"
Get-FileHash "$out/a/*","$out/b/*"

$sdk = Join-Path $env:USERPROFILE qnx800
tools/build-qnx.cmd $sdk "$out/smoke"
tools/build-qnx-verifier.cmd $sdk "$out/verifier"
tools/build-qnx-ipc.cmd $sdk prompt3 "$out/qnx"
tools/build-qnx-ipc.cmd $sdk race "$out/race"
dashboard/build-guest.cmd $sdk "$out/workbench"
foreach ($mode in @('qnx','race')) {
    Copy-Item "$out/smoke/framelock_hello","$out/verifier/verifier_tests" "$out/$mode"
}
$key = Join-Path $env:USERPROFILE '.ssh/id_ed25519'
./tools/deploy-qnx-ipc.ps1 -Guest qnxuser@127.0.0.1 -Build prompt3-qnx -ArtifactDirectory "$out/qnx" -IdentityFile $key -Transcript "$out/qnx.txt"
python tests/check_qnx_e2e.py "$out/qnx.txt"
./tools/deploy-qnx-ipc.ps1 -Guest qnxuser@127.0.0.1 -Build prompt3-race -ArtifactDirectory "$out/race" -IdentityFile $key -Transcript "$out/race.txt"
python tests/check_qnx_races.py "$out/race.txt"
python dashboard/test-guest.py "$out/workbench"
python dashboard/test-witness-guest.py "$out/workbench" "$out/witness.jsonl"
python dashboard/test-recovery-guest.py "$out/workbench" "$out/native-recovery.jsonl"
```

Start a separate session as described in the [dashboard README](../dashboard/README.md), then run `node dashboard/test-browser.mjs --live --witness --recovery` with `WORKBENCH_TEST_SESSION` pointing to that private session. To replay the archived native trace in the workbench, extract its `frame` objects as JSON Lines and open the resulting file with **Open recording**.

| Paired output | SHA-256 in both runs |
| --- | --- |
| Directional sweep | `b30edb680f4f03bacc592b171e47bc5914d2acf697eaa76fdae8399aaed45039` |
| Episodes | `c47faeb368b055e84bef86e6c6074d5ae0bd06b3755cbc9d0e9796a108fe229c` |
| Scenarios | `4513e01b00cdca65627bef54f3c84ef860b9ca46c17136d270896a60f1701b4b` |
| Tick outcomes | `3c806d22b7ba7c96bd9ebcdbcc4565a79fa9e0d012b8ed0a928f878f40e63356` |

Keep the current survey and strict revalidation policy on the feature branch. Before promotion, establish the use case's fault exposure and hold budget, then evaluate whether the sensing model can meet the 10 mm translation target without creating unacceptable false holds. Prompt 4.3 leaves the detector and its thresholds in place.
