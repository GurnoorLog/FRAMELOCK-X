# FRAMELOCK-X — PROMPT 3 (Windows 11 + real QNX 8.0)

**Mission:** Adversarial validation, fair baselines, reproducible experimental evidence, and remediation of critical simulation safety weaknesses. **Execute Prompt 3 only. Do not build the dashboard or submission video.**

Paste the text below into the Codex session with the existing `QNX_hack` repository open.

```text
# FRAMELOCK-X — PROMPT 3
# Adversarial Fault Injection, Honest Baselines, and Experimental Evidence

ROLE
You are the independent verification lead, senior embedded/QNX engineer, applied robotics researcher, and skeptical hackathon judge. Your responsibility is NOT to prove the project wins: it is to discover failures, quantify actual value against respectable baselines, fix high-priority defects where feasible, and produce fully reproducible evidence.

WORK IN THE EXISTING REPOSITORY — NO RESTART
- Windows 11 x86-64 repository: use the current QNX_hack working directory, not a guessed path.
- Existing QNX SDP 8.0 and gcc_ntox86_64 cross-compiler; discover the actual installation path from docs/QNX_SETUP.md.
- Existing VirtualBox VM: framelock-qnx8; real QNX 8.0.0 x86-64 guest; host SSH/SCP forwarding 127.0.0.1:22280 with previously verified transport options. Do not hardcode passwords.
- Prompt 0 PASS: real QNX ELF ran in guest.
- Prompt 1 PASS: 66/66 portable verifier cases on QNX, and supported Windows test suites.
- Prompt 2 PASS (USER-REPORTED; independently reconfirm with recorded commands): three native QNX processes, real IPC, sole motion pose owner, nine actual guest E2E tests; 32 ticks and 70 decisions matched in two seeded runs; host 12/12 CTest entries on three Windows build variants.
- Prompt 2 evidence locations: evidence/prompt2-qnx-ipc.txt, evidence/prompt2-e2e.jsonl, docs/IPC_DESIGN.md, docs/STATUS.md and docs/QNX_SETUP.md.
- Current known defects: post-reply grant might commit within expiry after safety dies; stall after server has received a request not yet tested; local UID/private directory trust; QNX x86-64-only wire format; compiled defaults; non-proven hard RT timing; heuristic uncertainty; correlated faults and common-mode offset can mislead or evade detection.

FIRST: READ AND INSPECT (do not infer APIs from this prompt)
Read completely as relevant:
- FRAMELOCK_X_CODEX_BUILD_PROMPTS.md (master contract, Prompt 3)
- FRAMELOCK_X_PROMPT_1_WINDOWS.md and FRAMELOCK_X_PROMPT_2_WINDOWS.md if present
- core/se2.*, core/verifier.*, core configuration
- qnx/ code, wire protocol, CLI/harness, scripts
- tests/, evidence/ from all previous phases
- docs/PROJECT_SPEC.md, ARCHITECTURE.md, ALGORITHM.md, IPC_DESIGN.md, TEST_PLAN.md, QNX_SETUP.md, STATUS.md, DECISIONS.md
- build system and CI files

Check actual APIs, fields, thresholds, and implementation BEFORE modifying code. Respect the versioned verifier API and existing QNX native IPC. Preserve prior tests and evidence; do not overwrite the provenance of earlier runs. Add new evidence with unique filenames.

PROJECT GOAL
FRAMELOCK-X provides *independent, simulated* spatial integrity checking and fail-closed authorization for a virtual robot. QNX 8.0 is the authoritative verifier/authorization engine. We need evidence that its time-aware spatial checks add meaningful, honest value beyond simpler, well-implemented monitoring, and that failures are not hidden.

NO physical robot, no motor or medical actuator interface, no claim of clinical or regulated safety. Simulator ground truth is available ONLY to the scenario generator and evaluator; it must NEVER become an input to the verifier or any baseline.

====================================================================
PHASE 0 — FREEZE A REPRODUCIBLE BEFORE-SNAPSHOT
====================================================================
1. Check git status; don't delete the user's work. Record git commit hash if committed and working tree modifications. Ask for user approval only for a truly destructive operation; otherwise preserve the workspace.
2. Run the prior nine QNX guest E2E checks using established scripts (if available) and existing Windows unit tests. Confirm processes are actually running on QNX.
3. Capture versions, toolchain selection, VM host/backend, active QNX guest, existing protocol schema, threshold configuration and last-known limits.
4. Write docs/PROMPT3_EXPERIMENT_PLAN.md with testable hypotheses, comparisons, scoring definitions, expected limitations, and reproducible commands. Do not pre-write favorable conclusions.
5. If guest access fails, preserve exact logs and continue host-only components, reporting QNX phase BLOCKED; never claim host results prove guest behavior.

====================================================================
PHASE 1 — FIRST ADDRESS THE HIGHEST-RISK LIMITATION
====================================================================
Explicitly investigate the time-of-check/time-of-use issue:
- In Prompt 2, a valid authorization reply can reach motion_sim, then safety may crash before motion_sim commits the virtual pose. Expiry alone does not imply instant revocation.
- Design deterministic schedules for: safety crash just before request; after request received but before reply; after affirmative reply but before pose commit; replay after restart; and safety stall while handling a request.
- Instrument each phase with deterministic test-only barrier points and event IDs in a strictly local simulator harness. No dependency on random sleeps to force race order. Do not introduce a production bypass or host right to mutate pose.
- Record *actual* commits, commands, epochs, monotonic times, and protocol errors; compare against clearly documented expected behavior.
- Preserve: no movement on missing/failed/expired/invalid grant; one-shot exact grant per committed tick.
- Honest guarantee boundary: for an already-delivered grant, immediate revocation cannot be inferred from an out-of-band crash unless there is a verified mechanism to enforce it. If fixing this is feasible within scope, implement a supported simulation protocol (e.g. a two-phase authorization/commit barrier) and prove its properties; otherwise clearly state the residual post-grant window and bound by measured/configured conditions. Avoid claiming an impossible atomic guarantee across a crashing process without evidence. Check for deadlock and error-path completeness.
- Don't destabilize the working system with a speculative rewrite; characterize first, then make the smallest justified fix, rerun all regressions, and document tradeoffs.

====================================================================
PHASE 2 — DETERMINISTIC SCENARIO MODEL AND FAULT INJECTOR
====================================================================
Build a versioned, reproducible scenario format (JSON recommended on HOST; actual QNX driver may use precompiled fixtures or a validated portable parser). Every scenario must explicitly state:
- scenario ID/version, seed, initial *true* pose, timestep and simulated time regime
- observation source ID, frame ID, capture timestamp, delivery timestamp, sequence, epoch, noise and uncertainty assumptions
- planned virtual commands and bounded increments
- injected fault type, start/end tick, affected sources and fault magnitude/time behavior
- the evaluator-only ground-truth state and objective target assertion(s)
- expected categories of behavior, not fabricated measured results.

Use independent deterministic PRNG streams per simulated source and per fault family; no hidden coupling via shared global RNG state. Simulation time and QNX monotonic live time must be CLEARLY distinguished. For replay, use an injectable clock interface, not reliance on real sleep delays. On QNX, use CLOCK_MONOTONIC for actual freshness and timeouts. Correctly handle capture-time vs delivery-time and clock-domain mismatches; do not treat remote clocks as synchronized without a defined mapping. Label if an episode is offline virtual-time replay or online guest-time execution.

Required fault campaign (at least these classes):
A. Healthy, stationary and moving, noisy observations near but within calibrated thresholds.
B. Optical camera/reference shift, abrupt and slow drift; near-threshold and unmistakable shifts.
C. Encoder position bias and separate anchored-landmark bias (single source at a time).
D. Short occlusion, extended loss, and dropped packets.
E. Old acquisition timestamp delivered now; delayed packet, jitter and bursting.
F. Reordered/duplicate sequences and invalid frame/epoch/session identifiers.
G. Tracking-source restart and registration-epoch rollover with explicit recovery.
H. Two sources drifting together; three-way inconsistency where isolation is not justified.
I. Common-mode correlated offset of all three sources; expect an undetectable/unsafe case under the present assumptions, not an artificial PASS.
J. Sensor values containing NaN, Inf, invalid covariance/uncertainty, malformed or truncated messages, command replay, stale permission, saturation/overflow-like numeric edge cases.
K. Safety service unavailable, stalled after receipt, crashed between grant phases; robot pose must be checked numerically.
L. Recovery after fault clearance, deliberate healthy revalidation and explicit completion; ensure recovery cannot be automatic merely from resumed heartbeats.

Include boundary cases: exact threshold, threshold ± a small epsilon, arrival/expiry at exact boundary, zero/negative/max allowed time deltas, angle wraparound at ±pi, epoch overflow/rollover if applicable, and extreme but finite coordinates. Verify whether thresholds are loaded or compiled defaults and document configuration provenance.

Keep scenarios physically plausible under declared mathematical constraints; don't construct only easy faults. No unsafe real-world activity is part of this simulator.

====================================================================
PHASE 3 — TWO HONEST INDEPENDENT BASELINES
====================================================================
Create SEPARATE implementation modules implementing the same decision interface and receiving the exact same observation stream and simulated command requests:

Baseline A — LIVE/FRESHNESS WATCHDOG:
A robust heartbeat, sequence and message-age checker using properly defined acquisition/delivery timestamps as far as its intended scope allows. It rejects missing/stale streams and invalid packets but does not analyze geometric consistency. Do not make it deliberately buggy.

Baseline B — REGISTRATION CONSISTENCY MONITOR:
A credible conventional geometric consistency threshold checker using available spatial sources and quality checks, with the same noise model, comparable calibration and sensible time freshness. It may detect disagreement, but does not implement FRAMELOCK-X's full evidence-based fault attribution, uncertainty growth model and revalidation protocol. Clearly document precisely what it includes and excludes. DO NOT label it "conventional" while depriving it of obvious, appropriate validation.

Candidate — FRAMELOCK-X full verifier:
Use the implemented real verifier, not a rewritten approximation, and the same command/authorization/evaluation interface.

FAIRNESS CONTRACT:
- Freeze the scenario corpus and metric definitions BEFORE examining aggregate candidate-versus-baseline results.
- Same seed, identical observations, timestamps, noise, faults, planned commands, initial pose, evaluation labels, and test schedule for every evaluator.
- Same authorization semantics when comparing whether a virtual tick commits; if baseline recovery models differ, report that separately rather than penalizing an unrelated feature.
- Calibrate any parameters using a declared training/calibration split only, then lock them for holdout. No tuning on the final evaluated seeds to manufacture improvement.
- Baselines have their own source modules; prohibit calling candidate functions as a shortcut unless a shared low-level math/validation primitive is explicitly justified.
- Report total numbers of attempts and outcomes. A favorable percentage without the denominator is unacceptable.
- Where extra independent evidence is genuinely required, label additional sensor requirements and include a matched-input ablation.

====================================================================
PHASE 4 — PRECISE METRICS AND TEST ORACLE
====================================================================
Develop an evaluator-only oracle under tests/ or tools/ (never linked into safety or motion_sim) and document its limits. Measure at minimum:
1. Number of total episodes, total motion requests and candidate commits.
2. Number of commits when the oracle declares the specific virtual command invalid (unsafe simulated commits) and valid commits blocked.
3. Fault episode recall, precision and detection delay (ticks/virtual milliseconds), with definitions for detection before the first affected command.
4. False hold rate on healthy commanded ticks, including clean noisy trajectories.
5. Correct attribution to source when independently identifiable; ambiguous result rate and incorrect specific attribution rate. Accept 'AMBIGUOUS' as correct when evidence cannot identify a source.
6. Recovery completion correctness, unauthorized recovery counts, and resumed-motion behavior.
7. Replay determinism with exact checksums/decision sequences; no dependence on nondeterministic scheduling in the offline oracle.
8. Protocol/authorization invariants: no commit without an exact current unused unexpired authorization, no pose mutation on denied tick, no valid authorization from an old epoch/session, fail-closed on transport errors.
9. Case-level pass/fail and reason codes, plus aggregate confusion matrices with denominators.
10. Observed QNX guest-side application timings ONLY for internal diagnosis if permitted and labeled; don't confuse QEMU timing with a hard real-time bound.

When uncertainty estimates are compared, distinguish well-calibrated coverage from heuristic thresholds. Report whether reference/landmark geometry makes isolation mathematically observable. Show honest failure examples, especially the common-mode shift.

Generate actual outputs mechanically:
- evidence/prompt3/scenarios/*.json or equivalent input fixtures
- evidence/prompt3/replay-results.jsonl (machine-readable, seeded, versioned)
- evidence/prompt3/results.csv (per scenario and per evaluator)
- evidence/prompt3/summary.md (GENERATED from results, including negative findings)
- docs/EXPERIMENTS.md (protocol, assumptions, interpretation and caveats)
- evidence/prompt3/manifest.json (git revision, build/toolchain versions, scenario corpus hash, configuration hash, command used, host vs QNX labels)

No handwritten fabricated score table. The report generator must validate required fields, denominators, missing cases, and dataset hashes.

====================================================================
PHASE 5 — ADVERSARIAL SOFTWARE TESTING
====================================================================
Test the portable verifier and native IPC robustly:
- Property-based or structured generated cases: SE(2) inverse/composition; angle wrapping; finite numeric constraints; monotonic sequence/epoch transitions; expiring and one-use grants; latching and recovery; pose unchanged on HOLD.
- Negative protocol tests: incorrect version and size, truncated packets, unknown enums, overlarge lengths, duplicate command ID, sequence wrap, malformed floats, invalid timestamps, bad epochs, server restart and process exit.
- Fault injection at precisely controlled process interaction points: pre-receive, post-receive/pre-reply, post-reply/pre-commit.
- Detect deadlocks and unhandled MsgReceive/MsgReply/MsgError paths and misused pulses. Confirm timeouts have appropriate coverage for send/reply states and document actual behavior, not assumed kernel guarantees.
- Regressions: all original Prompt 0/1/2 tests must remain intact and pass. Do not relax assertions or silently delete tests to improve pass rate.
- Add a bounded, deterministic fuzz corpus (portable on Windows, and run QNX-targeted negative integration tests where feasible). A fuzzer is not proof of all inputs, so report exact iterations/cases and crashes.
- Optional static analysis only if available without major new dependencies; prioritize repeatable runtime testing.

Security note: this is a virtual simulator, but test service discovery and local access assumptions. Do not overclaim that filesystem paths or local UID alone create authentication or protect against arbitrary local processes. Document threat scope and any missing security policy rather than implementing an unreviewed complicated security subsystem under deadline.

====================================================================
PHASE 6 — REAL QNX EXECUTION EVIDENCE
====================================================================
1. Use existing Windows cross-compile scripts and verified QNX toolchain. Inspect each built ELF with SDK readelf (real QNX Neutrino x86-64), compute SHA-256.
2. Reuse the retained running VM if available, never destroy/recreate its disk just for a benchmark. Never install/upgrade virtualization software or alter host security without authorization.
3. Transfer binaries with the documented working SSH/SCP negotiation, verify guest hashes, run actual separate QNX processes and capture guest identity and distinct PIDs.
4. Run a bounded representative subset of the scenario campaign with QNX-native IPC, including healthy, optical drift, stale-acquisition, ambiguity, recovery, fault while service stalled after request receipt, and post-grant crash window.
5. On every proposed virtual motion, compare logged pose BEFORE/AFTER and the exact authorization transaction. Do not accept safety's HOLD logs as proof if motion advances.
6. Provide numeric evidence and genuine console/process transcript. Kill only harness-owned processes; do not indiscriminately terminate system services.
7. Keep VM usable for later dashboard phase.
8. If full campaign exceeds practical VM runtime, keep full deterministic host replay plus clearly labeled QNX smoke/integration subset. State which results were Windows-host and which were real QNX guest.

TIMING/PUBLICATION RESTRICTIONS:
- Use QNX CLOCK_MONOTONIC for guest process event timing. Official QNX 8.0 documentation: https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.prog/topic/timing_Time_functions.html
- QNX TimerTimeout send/reply semantics: https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/t/timer_timeout.html
- Optional kernel traces require compatible instrumented kernel, according to QNX tracelogger docs: https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/t/tracelogger.html ; don't require this tool if unavailable, and don't claim kernel traces based on application logs.
- Verify the actual QNX license and hackathon permissions before distributing any QNX-specific performance evaluation. If unclear, keep timing results in untracked private files, exclude timing fields from public artifacts, and flag the approval requirement. Do not publish restricted SDK materials, VM images, credentials or licenses.
- VirtualBox/NEM and QNX VM timing are NOT a proven physical worst-case bound or medical safety guarantee.

====================================================================
PHASE 7 — GATE TO PROMPT 4
====================================================================
Write docs/PROMPT3_DECISION.md with:
- What performed genuinely better, worse or the same versus Baseline B; numeric proof with sample counts.
- At least one example in which FRAMELOCK-X adds genuinely new useful information (not merely vs a naïve watchdog). If no such case exists, say so, flag the innovation case as unproven, and propose a bounded algorithm improvement with a new held-out experiment. Do not invent a win.
- Verified capabilities, uncertainty and assumption violations, unobservable common-mode faults, false holds, crashes/stalls, remaining TOCTOU exposure, security limitations, and unknown physical timing behavior.
- Prioritized 3–5 technical follow-ups ranked by criticality and required effort.
- Complete reproducible commands from a fresh Windows checkout with SDK installed, and separate guest deployment/run procedure.
- Exact host and QNX test result matrix; each test suite must have measured count and exit code.

ACCEPTANCE GATE — PASS ONLY IF ALL ARE TRUE:
A. Host regression suites remain green; original Prompt 1's 66 cases and Prompt 2's nine QNX scenarios are not weakened.
B. At least two honest baselines run using identical input corpus, with frozen thresholds/configuration, result counts and auditable oracle labels.
C. At least 12 distinct scenario families are covered, with deterministic replay and documented seeds/manifest; include common-mode failure and the post-grant crash window.
D. Every tested denied virtual motion remains numerically stationary; successful applied steps correspond to valid exact authorization under the stated, honest guarantee boundary.
E. The QNX guest successfully executes native processes and a representative adversarial campaign, with logged guest identity, process IDs, SHA-256 and explicit outcomes.
F. Summary tables are programmatically generated from genuine experimental data, label host/QNX separately, include negative results, and can be reproduced.
G. No fabricated accuracy/latency scores, no hidden failed cases, no unauthorized medical-safety claims, no proprietary SDK files or secrets in repository.

If any gate fails: classify PARTIAL or BLOCKED precisely. You may fix defects within this scope and rerun. Do NOT alter tests or claims to fake PASS.

STRICT SCOPE BOUNDARY
- Do not implement Prompt 4 dashboard or cosmetic UI.
- Do not generate or upload a YouTube video.
- Do not replace verified QNX native IPC with a socket-only mock.
- Do not add neural networks, ROS, clouds, paid APIs or unrelated components.
- Do not allow host harness, test driver or baselines to mutate FRAMELOCK-X motion state outside the simulated motion owner's authorized path.
- Do not disable Windows security settings, edit firmware/BIOS, or request credentials.
- Do not claim clinical reliability, formally proven safety, novelty patentability, or hard real-time performance on physical hardware.

FINAL RESPONSE FORMAT
1. Changes/files added, exact implementation summary and git status.
2. Windows test matrix: counts, commands and observed exit codes.
3. QNX guest matrix: executable hashes, PIDs, scenarios and observed pose changes.
4. Baseline A vs B vs FRAMELOCK-X: computed metrics with denominators, negative findings and uncertainty.
5. Critical crash/stall race results, whether repaired and remaining guarantee gap.
6. Evidence files and reproducibility instructions.
7. Remaining limitations and top 3 critical risks.
8. PROMPT 3 verdict: PASS / PARTIAL / BLOCKED.
Stop here. Do not begin Prompt 4.

BEGIN IMPLEMENTATION.
```
