# FRAMELOCK-X — Codex Build Prompts

**Project:** FRAMELOCK-X — Active Spatial Integrity Verification for Real-Time Robotics  
**Intended category:** QNX Global Hackathon — Robotics & Medical  
**Target:** QNX Software Development Platform 8.0, x86_64 QEMU virtual target; Linux host  
**Submission deadline:** December 15, 2026, 20:00 Italy time  
**Goal:** A genuinely working, well-tested QNX 8.0 prototype with a coherent interactive demo. Not a medically certified system.  
**Usage:** Paste **Prompt 0** into Codex in a new empty repository. When Codex reports the completion checkpoint, paste Prompt 1, and continue sequentially. Do not paste everything as one blind execution request. Codex must implement and test the project, not just describe it.

## Prompt 0 — Master engineering contract and repository bootstrap

```text
You are my staff-level embedded systems engineer, QNX 8.0 specialist, numerical software engineer, and verification engineer. You will implement a real project in THIS repository, not produce a slide deck or a conceptual mockup.

PROJECT NAME
FRAMELOCK-X — Active Spatial Integrity Verification for Real-Time Robotics.

CONTEXT AND TARGET
- Intended entry category: Robotics & Medical in the QNX Global Hackathon.
- Target prize: Best of Robotics & Medical; aim for unusually strong quality across the FOUR equally weighted criteria: technological implementation, design, potential impact, innovation/AI creativity.
- Deadline: December 15, 2026 at 20:00 Europe/Rome.
- I have a QNX SDP 8.0 perpetual non-commercial single-user developer license deployed to my myQNX account. That does NOT mean the tools are necessarily installed on this computer. Never claim an install or successful QNX build without checking.
- Linux x86_64 development host; QNX 8.0 x86_64 guest under QEMU. Detect the actual distro and host capabilities; do not assume Fedora is a QNX-supported host without confirming.
- No physical robot, medical patient, actuator, or external camera. ALL robot motion is simulated. No real hardware control or medical use.
- Keep all proprietary QNX SDK components, system images, license keys, certificates, serials, account identifiers and private files OUT of Git and public artifacts. Use the user's official QNX installation, never download it from unauthorized mirrors.
- Open-source OUR source, tests, documentation and demo assets under an explicitly chosen license compatible with the actual code/dependencies. Do not copy proprietary SDK sources.
- Do not fabricate tests, results, screenshots, benchmarks, deployment, screenshots from QNX, or hardware evidence. If QNX cannot run here, mark the checkpoint BLOCKED and give exact missing steps rather than misrepresenting host-only tests.

ONE-SENTENCE PRODUCT DEFINITION
FRAMELOCK-X is a QNX-native supervisory system for a SIMULATED robot that checks the consistency of independent spatial observations, the capture time and uncertainty of each observation, and the validity of the active registration epoch BEFORE authorizing a simulated motion command; when confidence is insufficient it inhibits motion and explains why.

REAL PROBLEM
A robot may appear mechanically healthy while its optical/spatial frame is misregistered, a tracker has moved, observations have gone stale, or a sensor stream disagrees with independent references. Existing generic watchdogs detect process liveness, not necessarily spatial frame integrity. We are not claiming to have invented registration monitoring or formally proven medical safety.

DIFFERENTIATION
- Not another heartbeat watchdog, collision monitor, AI chatbot, or UI-only demo.
- Use multiple independent simulated spatial measurements and explicit assumptions about which ones are independent.
- Isolate an outlier only when evidence suffices; report AMBIGUOUS when insufficient. Explicitly recognize common-mode failures as a limitation.
- On a detected fault, request *active revalidation*: new independently acquired observations and a new registration/session epoch before resuming the simulation. This is NOT automatic physical movement or camera recalibration.
- The QNX-native safety process must make the real allow/hold decision. The host UI is a client/observer and cannot override it.

MVP SIMULATION DESIGN
- Use a deterministic 2D planar virtual robot with a moving point end-effector and visible reference markers. Prefer explainable 2D mathematics and reliable tests over fake photorealistic 3D. Optional 3D rendering can be added only AFTER core functionality works.
- Coordinates measured in meters. Use SE(2) rigid transformations (rotation and translation), fixed robot base/world frame, tracker/camera frame, and explicitly labeled frames.
- Three modeled observation streams:
  A) Robot encoder/kinematic pose estimate in the trusted base/world frame.
  B) Optical tracking observation in a camera frame, transformed to world using the active registration; can suffer camera-registration drift, occlusion, delay.
  C) Independent anchored reference/landmark pose estimate from a separate modeled sensor/channel with independent noise and faults. The synthetic independence assumption must be explicit and documented.
- Synthetic ground truth is available ONLY to the scenario generator and evaluation harness; NEVER feed ground truth to the verifier or use it to choose gate decisions.
- Each observation includes schema version, source, frame, sequence, session/registration epoch, capture timestamp on a documented clock, measured pose, uncertainty bound, and validity flags.
- The verifier checks schema validity, finite values, monotonic sequence numbers, matching epochs, reasonable ages, pose disagreement, reference-geometry consistency where available, and uncertainty.
- Use QNX monotonic time for observations captured inside the guest. Never compare unadjusted host and guest monotonic clocks.
- A conservative preliminary uncertainty formula may be r_i = k * sigma_i + v_max * age_i, with clear assumptions and configurable k/v_max. Treat it as an engineering heuristic to test, not as a mathematically proven bound. Pairwise errors are compared with combined uncertainty tolerances.
- A source may be isolated only if the other TWO independent sources agree within configured tolerances and the candidate outlier disagrees; if agreement pattern is insufficient/ambiguous, HOLD. Even for an isolated outlier, HOLD for MVP rather than allowing continued movement.
- State machine: INIT -> VERIFIED -> HOLD_FAULT or HOLD_STALE or HOLD_AMBIGUOUS -> REVALIDATING -> VERIFIED. On startup, process loss, stale data, malformed packets, missed verification deadline, or epoch mismatch the simulation is not authorized to move. Recovery requires fresh qualifying observations and explicit revalidation completion; document transition guards.
- All thresholds must be in a human-readable config file, validated, with units and rationale; initial targets may be 20-50 Hz simulation, observation TTL 150 ms and synthetic position noise ~5 mm, but adjust through documented tests, NOT by hard-coding desired output.

QNX ARCHITECTURE — MINIMUM REAL IMPLEMENTATION
- `framelock_safety` : QNX-native C or C++ process with actual native channel/message handling, deterministic verifier core and authorization logic.
- `framelock_sensor_sim` : another QNX process generating independent reproducible synthetic observations with optional fault injection, sending to safety via QNX native IPC.
- `framelock_motion_sim` : another QNX process that advances ONLY a virtual position and only after the safety service affirmatively authorizes each proposed simulated command; on timeout/lost safety server, no movement. Host tools must never write the virtual pose directly.
- Prefer a unidirectional, deadlock-free IPC call topology. Account for synchronous MsgSend blocking and timeouts. Use ChannelCreate, ConnectAttach, MsgSend, MsgReceive, MsgReply where applicable. Native IPC must not be a stub, a POSIX-only fake, or a host-generated log.
- `framelock_gateway` : lightweight bridge/telemetry mechanism so Linux host UI can request scenarios and display QNX state; implement AFTER native processes work. If guest networking is unavailable, a reproducible serial/JSONL QNX CLI demo is the fallback, without falsely claiming live host integration.
- QNX scheduling and timers: use documented priorities and monotonic timestamps. Use privileges responsibly; if scheduling calls cannot be configured in the guest, document the reason and don't claim hard real-time certification.
- Optional resource manager, QNX security policy and additional process isolation only after a functional MVP; do not treat them as required if they put the deadline at risk.
- Build with the installed QNX 8.0 toolchain: inspect QNX_HOST/QNX_TARGET and `qcc`; verify the correct compiler variant, typically `qcc -Vgcc_ntox86_64` for x86_64. Do not claim a QNX build succeeded because a Linux g++ build passed.

TEST DESIGN
- Seeded simulation with fixed replayable scenarios, including healthy runs, mild noise, false-positive controls, tracker-frame displacement, stale-but-recently-delivered observations, marker occlusion, epoch restart, out-of-order message, single-channel outlier, two-channel disagreement, and an explicitly undetectable correlated/common-mode fault.
- Compare against at least TWO independently implemented honest baselines:
  1) Process heartbeat / last-arrival freshness monitor;
  2) Conventional registration-disagreement-only monitor without multi-source isolation / temporal uncertainty or epoch validation.
- Use identical scenario seeds, data and evaluation definitions for all systems. No rigged comparisons. Report detection rate, misses, false alarms, state transition correctness, authorization errors, recovery behavior and observed latency with uncertainty/limits. A test run must document whether it was Linux-host, QNX-QEMU, or neither. Do not claim physical worst-case latency or certified safety from QEMU.
- Include tests of what the verifier CANNOT detect and reject any claim that it always isolates the right source.
- Do not publish proprietary benchmark/performance evaluations without confirming the actual QNX license and applicable hackathon permissions.

PRODUCT / UX
- Professional minimalist engineering-console aesthetic, not an AI-poster appearance.
- Diagram shows virtual robot target and its three estimated positions, frame axes, markers, ground truth visible only in a clearly labeled debug/test view; public runtime display should not inadvertently show the ground truth as if observed.
- Live status: VERIFIED, HOLD, AMBIGUOUS, REVALIDATING; readable explanation, fault timeline, sensor freshness, uncertainty, active epoch, QNX process status, last motion authorization decision.
- A single-click deterministic fault injection menu and Reset/Revalidate buttons which issue requests to QNX. UI must never directly force a motion authorization.
- QNX core remains functional if browser UI disconnects.

PROJECT QUALITY RULES
- Build actual source, not pseudocode. Deterministic unit and integration tests, CI for host-portable parts, explicit QNX manual/e2e steps, README with QNX version/target/toolchain, architecture and threat assumptions, methods, project limitations, and honest proof of QNX execution.
- All logs and decisions use explicit units and documented schema. Validate input and handle malformed/NaN/Inf, sequence wrap/restart and timeouts without crashes.
- Write simple maintainable C/C++ first; avoid unnecessary dependencies, ML models, cloud APIs, paid services, and ROS 2 unless a clear tested need arises.
- Don't aggressively delete unrelated files. Don't commit credentials. No artificial test pass or placeholder 'demo' implying functionality.
- Write docs/PROJECT_SPEC.md, docs/ARCHITECTURE.md, docs/TEST_PLAN.md, docs/DECISIONS.md, docs/STATUS.md and docs/QNX_SETUP.md. Update STATUS with verified vs unverified features and known blockers after every stage.

REPO STRUCTURE (ADAPT AS NECESSARY)
/qnx/                 native QNX processes, IPC headers, build scripts
/core/                platform-independent SE(2), temporal validity and verification logic
/sim/                 deterministic fault scenarios / evaluation reference truth
/tests/               host tests, integration fixtures, benchmark harness
/dashboard/           later host UI
/tools/               setup, build, deploy and run scripts
/docs/                specs, design decisions, exact setup, tests, evidence
/evidence/            reproducible logs and clearly labeled environment metadata

WORKFLOW AND STOP CONDITIONS
1. FIRST audit the current repository, available tools, installed host environment, QNX variables, QEMU, available memory/disk, compiler and VM. Read official documentation where available. Do not invent system paths.
2. Create project spec and architecture diagrams (Mermaid is fine), phase plan, threshold/config schema and threat model. Explain explicit assumptions, particularly observability and sensor independence.
3. Set up basic real project structure and host unit-test harness, `gitignore`, LICENSE choice and README. Keep proprietary files untracked.
4. Attempt a minimal QNX x86_64 hello-world build and, IF guest available, run it in QEMU. Record exact commands and observed output in docs/STATUS.md. If local QNX software requires user login/download, ask for only the necessary manual action, NEVER a password or license key.
5. DO NOT start the full dashboard or large implementation in this initial phase. Stop after documentation, repo skeleton and true environment verification. Show files created, commands executed, exact results, blockers and next suggested Codex prompt.

BEGIN NOW: carry out steps 1-5. Do not just provide a plan.
```

## Prompt 1 — Portable spatial verifier and rigorous unit tests

```text
Continue implementing FRAMELOCK-X in this repository. Read docs/PROJECT_SPEC.md, docs/ARCHITECTURE.md, docs/DECISIONS.md, docs/STATUS.md and all existing code first. Do not silently rewrite the project definition.

GOAL: deliver a working, fully tested platform-independent C++17 (or C11 where more suitable) verification core before QNX integration. Implement real files and run host tests.

1. Define a protocol with versioned structures for Pose2D, Observation, sensor SourceID, frame ID, session/registration epoch, monotonic acquisition timestamp, sequence, capture age, uncertainty with units, ProposedMotion and AuthorizationDecision. Validate NaN/Inf, overflow, malformed enums, invalid variances, future timestamps, duplicates and epoch mismatches.
2. Implement SE(2) transforms, inverse/composition and explicitly checked unit tests: translation, rotation, round-trip, and registration offset. Define camera-frame/world-frame conversions so all spatial comparisons happen in a common frame.
3. Implement freshness and uncertainty checks based on QNX-origin capture times when the program is on QNX. For host tests inject a deterministic clock and avoid wall-clock time. Configurable age limits and uncertainty growth from age / speed bound; spell out assumptions.
4. Implement pairwise spatial agreement across three independent position reports. Healthy: all required sources fresh and mutually consistent. Isolated outlier: two sources agree while third disagrees, otherwise ambiguous. The decision must always be HOLD unless all required sources have passed checks. Do not mistake 'two sources agree' for rigorous diagnosis if they share a failure mode; expose the limitation in docs.
5. Implement an explicit finite-state machine for INIT/VERIFIED/HOLD_FAULT/HOLD_STALE/HOLD_AMBIGUOUS/REVALIDATING; on restart or missing inputs default to HOLD. New registration epoch and fresh independent observations are needed for revalidation; stale authorization from earlier epoch must never pass.
6. Implement decision reason codes, source evidence, state transitions and deterministic JSONL or CSV export without exposing simulator truth.
7. Add small test fixtures and >30 meaningful assert-based unit tests (not a cosmetic test count): clean movement, sensor bias, single offset, two contradictory errors, delays, reordered data, occlusion, one stream stopping, restart, new epoch, false rejection under configured noise, and unobservable common-mode offset. Every test asserts an expected state/authorization.
8. Implement a basic host CLI that reads a small scenario fixture and emits decisions. Build with CMake or a simple Makefile, strict warnings, sanitizers when supported; no high-dependency frameworks.
9. Document algorithms, configuration and their limitations in docs/ALGORITHM.md. Record EXACT passing/failing tests and commands in docs/STATUS.md.

STOP before QNX IPC integration or UI. Report what was actually compiled and tested, problems remaining, and the minimum next action.
```

## Prompt 2 — Real QNX 8.0 IPC and closed-loop virtual motion

```text
Continue FRAMELOCK-X from the current code and docs. READ the project spec and STATUS first. Do NOT claim QNX execution without a real QNX target test. Your priority is functional end-to-end native QNX, not graphics.

GOAL: compile and run the real verification engine in QNX 8.0 x86_64 in QEMU, with separate native QNX processes.

1. Use the installed QNX SDK, verifying qnxsdp-env.sh, QNX_HOST, QNX_TARGET, `qcc` version and installed target components. Generate build scripts for QNX x86_64. Do not commit SDK or target images.
2. Implement `framelock_safety` as QNX-native IPC server (ChannelCreate, MsgReceive, MsgReply) wrapping the portable verifier. Do not use a fake Linux implementation as final evidence.
3. Implement `framelock_sensor_sim` as independent QNX process generating three streams with deterministic seeds, sequence, source epochs and QNX clock_gettime(CLOCK_MONOTONIC) capture timestamps; genuine QNX MsgSend calls deliver observations to safety.
4. Implement `framelock_motion_sim` as a separate QNX process. It proposes a simulated 2D incremental motion and requests authorization through native IPC on every update; movement only occurs if safety approves that exact command/session/epoch/sequence within its expiration policy. On service timeout, rejection, process crash, or invalid reply it remains stationary. Do not permit an unmediated host UI path to set pose.
5. Explicitly avoid circular synchronous IPC deadlocks: draw IPC dependency directions and use bounded timeouts. Handle pulses correctly if used (zero rcvid). Validate message sizes/versions before parsing. Log rejected malformed messages.
6. Simulated position and other outputs should be observable with an honest terminal CLI and JSONL event logs ON QNX. Networking/host UI is optional at this stage.
7. Build a QNX-specific test: normal motion progresses; injected camera-frame drift triggers HOLD; motion stops; a valid revalidation with a new epoch resumes. Kill the safety process midrun and verify no motion while unavailable. Capture results and commands into evidence/ with environment labels.
8. If QNX VM, networking, deployment or permissions are unavailable, stop and log the exact blocked step. Keep a host-only build to support development but never substitute it for QNX proof.
9. Ensure README tells a reviewer how to compile, transfer, and execute binaries on QNX 8.0 QEMU with the observed toolchain, not merely generic Linux commands.

STOP once end-to-end QNX core is working or an accurately documented blocker has been reached. Do not build the UI yet.
```

## Prompt 3 — Fault injection, baselines, experiments and evidence

```text
Read FRAMELOCK-X spec/architecture/status/code and continue the implemented native QNX system.

GOAL: prove rigorously what the verifier does and doesn't detect with reproducible synthetic experiments, without overstating physical safety or timing guarantees.

1. Build deterministic seedable scenarios. Each fixture declares start pose, stream rates, noise and jitter, faults, epoch changes, ground-truth labels and expected decisions. Only evaluation harness accesses ground truth, never verifier.
2. Required scenarios: healthy with noise, camera/reference drift, tracking occlusion, delivered-now-but-captured-earlier sensor data, out-of-order/duplicate sequence, source restart/epoch mismatch, encoder bias, landmark-channel bias, ambiguous double-fault, process crash/no response, correlated common-mode error that cannot be reliably detected.
3. Implement two honest baselines as separate modules: (A) heartbeat/arrival freshness only; (B) conventional position registration disagreement threshold without multi-source fault isolation, source epochs or time-uncertainty growth. Do not intentionally sabotage baseline quality.
4. Create a fair replay runner that feeds the same observations, clock, faults and random seed to all evaluators. Record detection true/false positives/negatives, false motion holds, command authorizations when truth says reference is invalid, recovery success/failure and decision reasons. Make ground-truth labeling limitations clear.
5. Add property tests (no motion if unverified; no cross-epoch authorization; replay deterministic; malformed inputs cannot authorize motion). Fuzz malformed messages in host harness where possible.
6. Create a human-readable Markdown/CSV report GENERATED FROM TEST DATA, not handwritten victory claims. Include per-scenario results and failures. Mark host simulation vs actual QNX execution on every result.
7. If permitted by applicable QNX terms, instrument and report QNX-observed timing measurements with exact environment and non-hard-real-time caveats. Do NOT distribute restricted SDK materials or publish performance evaluations until license permissions are verified.
8. Ensure at least one experiment shows a meaningful difference from the registration-only baseline; if it doesn't, state the truth and improve the method rather than tuning only to the chosen examples.
9. Save scripts to reproduce all results with one documented command and a manual QNX e2e counterpart.

RUN tests and report exact results. STOP before dashboard implementation.
```

## Prompt 4 — Professional interactive simulation dashboard

```text
Read the FRAMELOCK-X actual code, docs, QNX STATUS, event schemas and test outputs. Build a functional polished visualization that reflects REAL decisions from the QNX-native system.

GOAL: an elegant, minimal, interactive engineering cockpit for the working QNX 8.0 simulated robot. This is a product interface, not decorative screenshots.

STACK
- Prefer React + TypeScript + Vite frontend on Linux and a lightweight local gateway using a dependency-minimal implementation already compatible with the repo. No cloud service, auth service, paid API, or LLM required.
- Core source of truth is QNX safety/motion services, not browser JavaScript.
- Use WebSocket or streamed JSON through a QNX-to-host bridge where feasible; rigorously label 'LIVE QNX', 'REPLAY FROM QNX', and 'HOST-ONLY DEMO' modes. Never silently fall back to host simulation while displaying LIVE QNX.

FEATURES
1. Main display: 2D robotic workspace; base frame, camera frame, anchored landmarks, commanded path, three colored observed end-effector estimates, estimated uncertainty regions and last authorized virtual position. A test/developer view can show the ground truth but label it clearly and never feed it into verifier.
2. Status bar: actual QNX backend connected/disconnected, safety state, motion allowed/held, current epoch, time since last valid observation, reason code and latest IPC decision.
3. Deterministic scenarios: normal, reference shift, stale measurement, tracking loss, encoder discrepancy, landmark discrepancy, epoch restart, ambiguous multi-fault. Buttons send scenario requests to the QNX simulator/gateway. Display a state transition timeline.
4. 'Revalidate' triggers the documented fresh observation/new epoch workflow and displays the result. A GUI button cannot force a bypass.
5. Evidence pane: why the decision occurred, sensor residuals/ages/confidence, source fault hypothesis or AMBIGUOUS, compare with honest baseline(s) using the SAME replay.
6. Small replay timeline or scrubber from recorded JSONL; a 150-180 second guided demo should be visually understandable without technical narration.
7. Minimal Apple-like engineering visual language with professional typography, restrained blue/teal or neutral colors, responsive layout. Avoid oversized gradients, AI art, distracting animations and inaccessible status colors. Include keyboard operation and readable legends.

BACKEND CONSTRAINTS
- On disconnect mark the status disconnected; never continue showing stale telemetry as live.
- Sanitize and validate data, bound telemetry queues, no hardcoded fake decision statuses, no autonomous motion from UI.
- Keep QNX core running with dashboard stopped.

TESTS
- E2E: normal to fault to HOLD to successful revalidation to normal; disconnect; replay; two-fault ambiguous; UI never overrides backend.
- Capture genuine running screenshots/video ONLY if demonstrably executed; do not fabricate.
- Update README quickstart, screenshots notes, docs/STATUS.md.

Run builds/tests and stop after producing a coherent functional dashboard; report observed QNX connectivity mode.
```

## Prompt 5 — Final independent audit, demo script and submission package

```text
You are now reviewing FRAMELOCK-X as a skeptical QNX engineer and Robotics & Medical hackathon judge. Read every relevant spec, test and code file before reporting success. Do not hide failures.

Official judging criteria, each weighted 25%: (1) technological implementation genuinely building/running on QNX 8.0; (2) coherent product design, not a technical proof-of-concept only; (3) credible market impact and why real-time OS matters; (4) creative non-obvious design and genuine domain understanding.

TASKS
1. Full clean build, host unit/integration tests, static checks, code formatting, dependencies and license audit; QNX cross-build. When accessible, clean QNX 8.0 x86_64 QEMU deployment and real end-to-end test. Record exact commands, version/target/toolchain and outputs. Label failures honestly.
2. Review IPC design for blocked MsgSend, unreplied rcvid, deadlocks, message versioning, timeouts, error checking and accidental bypass of the QNX motion gate. Verify the core works without UI and no motion on safety process crash.
3. Independent math review: SE(2) transformations, assumptions about sensor independence, capture-time vs arrival-time, noise bounds, correlated-error limitations and explicit safety claims.
4. Re-run all seeded scenarios and baselines. Automatically produce a transparent results table with actual results and pass/fail counts. Do not invent percentages or microsecond claims.
5. Identify the three highest-impact deficiencies, fix any achievable blocking problems first, then run regressions again.
6. Build a concise <3-minute YouTube demo PLAN and voice-over SCRIPT with timestamps. Show real QNX guest proof, normal simulation, injected spatial shift, QNX HOLD event, explanation, revalidation, and key test findings. Do not use copyrighted music or third-party logos without permission. Do not upload to YouTube unless authorized/able; prepare files and instructions.
7. Generate docs/SUBMISSION.md: project tagline, inspiration, problem, what it does, QNX technologies used, technical architecture, real validation evidence, innovation relative to basic watchdog and registration monitors, limitations, reproducible build+run steps, and future work.
8. Make open source repo submission-ready: top-level LICENSE, README, .gitignore, source and assets, setup instructions, no keys/serials/private emails/SDK binaries, no prohibited protected content. Run a secret scan for accidental leaks.
9. Final skeptical judge score out of 10 for each category with supporting EVIDENCE, deficiencies and unanswered questions. No empty hype and no fabricated wins.

STOP with a final verification matrix: confirmed on QNX, host-only tested, untested, and blocked; exact files/commands/results and what still requires human action.
```

## QNX documentation to hand to Codex

- [QNX SDP 8.0 installation](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.qnxsdp.quickstart/topic/install_host.html)
- [QNX 8.0 requirements](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.qnxsdp.quickstart/topic/requirements.html)
- [Quick Start Target Image for QEMU](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti_qemu/getting_started.html)
- [QNX 8.0 qcc compiler](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/q/qcc.html)
- [QNX 8.0 message-passing architecture](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.getting_started/topic/s1_msg_Architecture_and_structure.html)
- [QNX 8.0 clocks](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.prog/topic/timing_Time_functions.html)
- [QNX 8.0 security policies](https://qnx.com/developers/docs/8.0/com.qnx.doc.security.system/topic/manual/using_security_policies.html)
- [QNX hackathon rules](https://qnx.devpost.com/rules)

## Human preflight checklist

1. Confirm competition eligibility independently: the supplied official rules say individuals must be at least **18 at the time of entry**. Building the project alone does not change that rule.
2. Log into the official QNX Software Center yourself and install QNX SDP 8.0 and the QEMU Quick Start Target Image through authorized means. Codex should never request your account password or license key.
3. Verify the license applicable to your installation before publicly sharing QNX-specific performance evaluations or making high-risk medical claims; keep the project purely simulated.
4. Provide Codex filesystem access to the new repo and shell. After each prompt, examine the reported actual test logs and docs/STATUS.md rather than treating 'done' as evidence.
5. The current QNX QEMU quick-start documentation shows the optional package `com.qnx.qnx800.quickstart.qemu`, `source qnxsdp-env.sh` and `mkqnximage --run`; Codex should verify actual installed paths and installed tools rather than assuming identical setup on every host.
