# Prompt 4.1 independent spatial witness

The optional landmark-range witness caught all 21 tested common-mode translation attempts that the original verifier allowed. Geometry B with the same ranges also caught all 21. The witness branch trades availability for a separate translation constraint and explicit recovery. Keep the original release at `07fd70d`.

The initial checkout was clean and based on `07fd70d`. The experiment control is the original three-source configuration. The regenerated historical results CSV has the frozen SHA-256 `4cd539027845693dc04c3dba0d3bff63ac2fc099269ed48ca0f8b17b35dab4dd`. The release source ZIP SHA-256 is `d245a03c5103ab930303f8ac4e444ae3d33a6e72717f260c9937fc5e2abbcc7f`. Development and comparison artifacts occupy separate feature directories.

## Measurement and authority

The release maps encoder, optical, and registration-reference observations into a common SE(2) world frame. Pairwise residuals are invariant under a common rigid shift, so mutually consistent measurements can all be wrong. The release checks source/frame identity, quality, bounded observation age, acquisition alignment, epoch, and uncertainty. The QNX safety service checks the exact command identity, consumes the eligible grant once, and owns the committed pose and durable transaction state. The host workbench receives actual service decisions and pose through the guest adapter. The legacy experiment runner injects faults deterministically and scores outcomes against simulator oracle labels outside the verifier.

The synthetic witness measures scalar range to three surveyed landmarks in metres at `(-0.60,-0.38)`, `(0.75,-0.31)`, and `(-0.16,0.83)`. The survey is fixed in the verifier's configured world coordinate convention. Measurement generation uses the simulator's input position before primary corruption, a separate noise stream, and the surveyed landmark coordinates. It never applies the registration transform under test. In native runs, the plant starts each acquisition from the last authoritative simulated pose. The offline harness has a separate latent position. The verifier receives only observations, identities, timestamps and configured calibration. Changing the episode's hidden pose and oracle after generation leaves verifier input byte-identical.

For landmark $a_i$, predicted range is $\|p_e-a_i\|_2$, measured range is $r_i$, and the absolute residual is $|\|p_e-a_i\|_2-r_i|$. The reverse triangle inequality bounds the change in a range by the encoder translation error. Adding witness uncertainty and the witness motion allowance gives the limit $R_e+k\sigma_w+v_{max}(t-t_w)+m$, where $R_e=k\sigma_e+v_{max}(t-t_e)$ and $m$ is the configured position margin. An above-limit residual on any landmark vetoes motion. This is an engineering tolerance in metres based on calibrated bounds and a speed limit. The multiplier does not supply a joint confidence guarantee.

Centered ranges do not observe heading. The survey rejects twice the triangle area below 0.10 m². Noncollinearity does not guarantee good local conditioning, particularly far from the landmarks. This revision sets no operating envelope or Jacobian condition bound. Shared heading errors, sub-threshold shifts, and mutually consistent changes to all primary sources and the witness remain possible. A disagreement cannot uniquely distinguish a witness fault from a common primary fault.

## Runtime path and recovery

The original three-source selector runs first. The witness can only veto otherwise eligible motion. The packet encodes version, source, frame, calibration identity, registration epoch, independent session, sequence, capture time, validity, sigma, and three positive finite ranges. Receipt is stamped by safety. Safety checks capture ≤ receipt ≤ decision, expiry, cross-source skew, monotonic sequence and capture, current epoch, expected session, and survey geometry. Age at the TTL boundary is expired. The earlier witness expiry constrains the original grant lifetime.

Witness-enabled sessions latch a hold on missing, stale, malformed, unobservable, or inconsistent evidence. Restoring observations leaves the hold latched. Begin/finish revalidation needs fresh evidence for the requested epoch before a subsequent fresh transaction can move. Witness disagreement is ambiguous. Original source disagreements retain their existing diagnosis. Restart starts held, keeps its private persisted witness policy, and reconciles authoritative pose from durable state. A missing or changed policy file causes restart to refuse operation. Use a fresh private run directory when switching from pre-feature binaries.

Native QNX IPC keeps the version 2 envelope and exact legacy lengths. New `W_OBSERVE_WITNESS` adds 13 64-bit words to the observation request and grows the receive maximum to 392 bytes. Transport-level role and size checks remain in the safety service. The enhanced native binaries are `framelock_safety`, `framelock_sensor_sim`, `framelock_motion_sim`, `framelock_ctl`, and the dashboard's `workbench_sensor`. Windows replay provides the portable equivalent. The workbench displays actual range residuals, limits, age, landmarks, and decision contribution with separate live and replay labels. An unknown reply remains unknown in that captured event after later reconciliation shows whether a commit occurred.

## Matched comparison

The campaign uses development seeds 83 and 139 and a separately frozen holdout with seeds 1709, 1949, 2087, and 2203. Holdout contains 55 episodes of eight ticks, including three copies of the original historical common-mode episodes. Each arm shares identical commands, primary observations, fault schedules, seeds, and scorer labels. Geometry B additionally receives the exact witness packets and applies the same range criterion. Its original fixed pair thresholds and automatic gate reopening remain in place. FRAMELOCK-X enforces explicit revalidation. The result compares detection and the differing recovery policies independently.

Two final holdout runs produced byte-identical scenarios, per-episode CSV, and tick outcomes. The [freeze](../evidence/witness-v1/freeze.json) records source, configuration, fixtures, and replay executable hashes. The [episode data](../evidence/witness-v1/episodes.csv) retains every scored episode. The held-out score matched the earlier frozen run after a replay-local initialization change required by MSVC's warning policy. Development identified stale packets that also failed ordering. The final diagnostic reports staleness and continues to reject both conditions.

| Holdout measure | Original | FRAMELOCK-X with witness | Geometry B with witness |
| --- | ---: | ---: | ---: |
| Correct observation detection | 379/440 | 328/440 | 328/440 |
| Fault ticks detected | 20/65 | 41/65 | 41/65 |
| Fault episodes detected | 8/23 | 15/23 | 15/23 |
| Invalid motion attempts committed | 45/65 | 24/65 | 24/65 |
| Valid attempts held | 40/375 | 185/375 | 88/375 |
| Direct spatial false holds | 0 | 12 | 12 |
| Witness availability holds | 0 | 76 | 76 |
| Valid attempts held by recovery policy | 24 | 97 | 0 |
| Expected ambiguity reported | 12/24 | 24/24 | 12/24 |
| Correct specific attribution when identifiable | 0/8 | 0/8 | 0/8 |
| Explicit recovery completions | 0/4 | 4/4 | 0/4 |
| Premature resumes | 0 | 0 | 4 |
| Commits during 16 clearance ticks | 0/16 | 12/16 | 16/16 |

Observation detection accuracy is TP + TN over all attempts using the oracle's invalid-command label. A spatial false hold is an otherwise valid attempt vetoed by a spatial reason. Availability covers invalid-age, missing, metadata and unobservable witness evidence. The original's other 16 valid holds followed a requested epoch change in restoration episodes where it remained healthy and did not enter recovery. Ambiguity was reported on 20, 85, and 65 total ticks respectively. None of the arms reported a specific source for the eight identifiable fault ticks. The additional 145 valid holds versus the original include availability and the continued requirement to revalidate. Compared with Geometry B with the witness, the candidate held 97 additional valid attempts and avoided four premature resumes.

### Scenario outcomes

Each cell gives invalid commits and valid holds, in that order. The second column gives the common number of invalid attempts.

| Family | Invalid attempts | Original | FRAMELOCK-X with witness | Geometry B with witness |
| --- | ---: | ---: | ---: | ---: |
| Healthy | 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| Healthy noise | 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| Source drift | 8 | 0 / 12 | 0 / 12 | 0 / 0 |
| Shared translation | 12 | 12 / 0 | 0 / 12 | 0 / 0 |
| Historical shared translation | 9 | 9 / 0 | 0 / 9 | 0 / 0 |
| Witness-only bias | 0 | 0 / 0 | 0 / 24 | 0 / 12 |
| Witness and one source correlated | 12 | 0 / 12 | 0 / 12 | 0 / 0 |
| All sources and witness correlated | 12 | 12 / 0 | 12 / 0 | 12 / 0 |
| Shared heading | 12 | 12 / 0 | 12 / 0 | 12 / 0 |
| Stale witness | 0 | 0 / 0 | 0 / 24 | 0 / 12 |
| Missing witness | 0 | 0 / 0 | 0 / 24 | 0 / 12 |
| Restoration | 0 | 0 / 16 | 0 / 12 | 0 / 8 |
| Calibration mismatch | 0 | 0 / 0 | 0 / 24 | 0 / 12 |
| Degenerate survey | 0 | 0 / 0 | 0 / 32 | 0 / 32 |

Interruption and reconciliation are exercised in the native transaction suite. The instrumented interruption after commit and before reply produced an unknown client outcome. Restart reported the already-committed pose `(0.031942881058 m, 0.008223715822 m, 0.016 rad)` and held it until revalidation. The first subsequent commit advanced to `(0.035926369751 m, 0.009287585094 m, 0.018 rad)`. The degenerate survey held the origin. The captured [native replay](../evidence/witness-v1/native-replay.jsonl) includes live sensor range evidence and a captured unknown outcome.

## Verification and reproduction

- Windows MinGW, MSVC, and MSVC AddressSanitizer each passed 12 of 12 CTest cases. The witness-specific CLI boundary suite passed for all three builds.
- QNX 8.0 x86-64 passed the smoke check, 66/66 portable verifier cases and T1–T9, with 32 identical logical ticks and 70 identical safety decisions. Two independent race runs each passed all seven cases. The ordinary and race harnesses verified uploaded SHA-256 values before execution. Both private witness sessions verified 4/4 uploaded files. The native suite covered healthy motion, common shift, independent bias, one-source correlation, stale, missing, calibration mismatch, fresh recovery, lost reply, restart, and degeneracy. The existing QNX workbench guest test also passed with the witness disabled.
- Chrome passed the live and replay interaction suite at 1440×900 and the replay layout checks at 1920×1080 and 390×844. Checks covered original recordings, navigation, timeline controls, captured unknown outcomes, the frozen experiment view, live witness disagreement, authoritative pose agreement, and disconnect. The live disagreement and mobile replay screenshots were inspected. See `build/prompt4_1/screenshots/witness-live-1440.png` and `build/prompt4_1/screenshots/witness-replay-390.png`.

Run from the repository root. Build the Windows host using the existing CMake workflow before the following commands. Use a fresh freeze path and output directories for a new executable.

```powershell
ctest --test-dir build/prompt4_1/gcc --output-on-failure
python tests/check_witness.py build/prompt4_1/gcc/framelock_replay.exe
python tools/witness_experiment.py dev --cli build/prompt4_1/gcc/framelock_replay.exe --output build/witness-dev --freeze build/witness-freeze.json
python tools/witness_experiment.py freeze --cli build/prompt4_1/gcc/framelock_replay.exe --output build/witness-dev --freeze build/witness-freeze.json
python tools/witness_experiment.py holdout --cli build/prompt4_1/gcc/framelock_replay.exe --output build/witness-a --freeze build/witness-freeze.json
python tools/witness_experiment.py holdout --cli build/prompt4_1/gcc/framelock_replay.exe --output build/witness-b --freeze build/witness-freeze.json
tools/build-qnx-ipc.cmd "$env:USERPROFILE/qnx800" prompt3 build/witness-qnx
tools/build-qnx-ipc.cmd "$env:USERPROFILE/qnx800" race build/witness-race
dashboard/build-guest.cmd "$env:USERPROFILE/qnx800" build/witness-workbench
python dashboard/test-witness-guest.py build/witness-workbench build/witness-native.jsonl
```

Use the [QNX setup instructions](QNX_SETUP.md) and `tools/deploy-qnx-ipc.ps1` to execute the original harnesses. See the [workbench instructions](../dashboard/README.md) for a separate live browser session. Development, holdout, shell transcripts and browser screenshots are generated under `build/prompt4_1`.

The final replay's SHA-256 is `ca86261040cbacdc3a8901bc8a996dde57adc5e09ce064f51b48d8b8a39957e8`. The two holdout runs matched at `9691981da47e7e51e113d9ae575aeb11b899a00eff9d2bf417bef9e7bbe3c75a` for the episode CSV, `806bc531768cfd1434cc6941c1fb92ab8ec48b28887e1e824875cfff44c3c59e` for scenarios, and `6f7ed0948ec93afad7db4beebdaf3852e14559ca36e6aa5dfe7e8040f55953f9` for tick outcomes.

## Files and release decision

- `core/verifier.{c,h}`, `qnx/ipc.{c,h}`, and the safety, sensor and control QNX sources add the optional veto and native evidence.
- `tools/replay.c`, `tools/run_experiments.py`, `tools/witness_experiment.py`, `sim/witness_campaign.py`, and `tests/check_witness.py` add replay, the matched campaign, and boundary checks.
- Dashboard gateway, guest adapter, browser test, native guest test, and web files carry and present witness telemetry.
- The project README, dashboard README, architecture, algorithm, IPC, test plan, and status docs describe the option. `evidence/witness-v1` contains the feature's frozen aggregate and native replay.

Keep the witness opt-in on the feature branch. The comparison establishes a benefit against isolated translation common mode and an availability penalty. It gives no detection advantage over Geometry B with equivalent ranges. Next, characterize the range geometry over the simulated operating area and rerun a predeclared availability and recovery comparison before considering release adoption.
