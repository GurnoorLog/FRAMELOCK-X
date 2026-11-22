# FRAMELOCK-X — Prompt 1: Portable Spatial-Integrity Verifier

**Run in your existing Windows 11 Codex session, inside `QNX_hack`.** Complete **only Prompt 1**. This adapts the original `FRAMELOCK_X_CODEX_BUILD_PROMPTS.md` Prompt 1 to the now-verified Windows/QNX environment.

```text
# FRAMELOCK-X — PROMPT 1
# Portable Spatial-Integrity Verification Core + Rigorous Tests

ROLE
Act as a senior robotics software, numerical methods, and verification engineer. Implement actual source code, execute tests, report evidence. Do not produce only plans or pseudo-code.

STATE OF THE PROJECT — VERIFIED PRECONDITIONS
- Windows 11 x86-64 development host, repository is the CURRENT QNX_hack folder.
- Existing C11 SE(2) source and 9 Windows host tests pass with MinGW GCC and MSVC; MSVC AddressSanitizer suite also passes.
- Genuine QNX SDP 8.0 x86-64 toolchain is installed; qcc -Vgcc_ntox86_64 cross-build passed.
- Real QNX 8.0 x86-64 guest named `framelock-qnx8` runs in VirtualBox 7.2.22 on Windows Hypervisor Platform/NEM.
- The previous QNX hello-world ELF was transferred by SCP, SHA-256 matched, executed on the guest, and exited 0.
- Previous QNX guest access uses NAT loopback 127.0.0.1:22280 with the documented cipher/MAC parameters. DO NOT hardcode credentials. Read docs/QNX_SETUP.md for validated commands.
- Prompt 0 is PASS. Prompt 1 has NOT started.

BEFORE WRITING CODE
1. Read the complete FRAMELOCK_X_CODEX_BUILD_PROMPTS.md, especially the master engineering contract and original Prompt 1.
2. Read docs/PROJECT_SPEC.md, docs/ARCHITECTURE.md, docs/DECISIONS.md, docs/TEST_PLAN.md, docs/STATUS.md and docs/QNX_SETUP.md.
3. Inspect CMakeLists.txt/build scripts, existing core/se2.c and .h, and all tests. Use the real observed names/paths; do not guess.
4. Preserve working code and the verified Windows/QNX build paths. Check git status first. Do not discard user changes.
5. Record any contradiction between the existing specifications and this prompt in docs/DECISIONS.md and use the stricter fail-closed behavior. No hidden redesign.

MISSION
Create a dependency-light, portable C11 spatial verification library for a *simulated 2D robot*. Its job is to check three independent, modeled spatial observations against capture timestamps, registration epochs, data integrity, and uncertainty. It must return an auditable verdict and an authorization decision for SIMULATED motion.

Do not implement QNX native IPC, QNX motion process, the full fault-injection lab, baselines, React, or a dashboard in this phase. Those are Prompts 2–4.

A. DEFINE AN EXPLICIT, VERSIONED C API
Implement versioned structures, headers, and enums for:
- Pose2D (x/y meters, orientation radians), explicit reference frame IDs;
- SourceID: encoder/kinematic, optical camera tracker, independent anchored reference;
- Observation including schema version, source/frame IDs, capture timestamp, receipt timestamp when relevant, increasing sequence number, registration/session epoch, pose, documented positional/rotational uncertainty, validity flag;
- Registration transform(s) between camera and world, with version/epoch;
- ProposedMotion and AuthorizationDecision, including proposed command ID/epoch;
- VerificationConfig with every threshold and unit explicit;
- ReasonCode, per-source diagnosis and evidence; verifier state and prior sequence/capture-time records.

Use fixed-width integer types and checked timestamp arithmetic. Prefer integer nanoseconds for monotonic times. Do not compare host and guest monotonic timestamps without an explicit clock relationship. Avoid implicit memory layouts as a cross-platform wire protocol: if serialization is implemented, use a deliberate versioned format with bounds checking, not a raw C struct dump.

Validate ALL externally supplied values: null pointer, illegal enum, invalid version, NaN, +/-Inf, negative sigma, zero/invalid thresholds, extremely large numbers, malformed frame, invalid timestamp, future capture, age overflow, duplicate/out-of-order sequence, stale prior session or registration epoch, duplicate source, and contradictory configuration. Bad input must never authorize motion or crash.

B. COMPLETE THE SE(2) GEOMETRY
Extend the existing working C11 module, not replace it without justification:
- Identity, compose, invert, transform a point and pose;
- Explicit camera-to-world conversion using the currently authorized registration transform;
- Angular wrap and minimum absolute angular distance;
- Clear source-frame conventions, radians/meters, no ambiguous frame multiplication order;
- Numerical edge behavior and finite-input validation.

Test transformations against analytically computed expected values; do not compare two implementations with the same underlying logic and call that independent validation. Include tests for registration offset/drift and inverse round-trips.

C. TEMPORAL VALIDITY AND UNCERTAINTY
Implement a deterministic verifier_clock(now_ns) contract. Host tests inject `now_ns` explicitly. On the QNX guest, future process integration will use a QNX monotonic clock; there must be no wall-clock dependency inside the verifier.
- Distinguish ACQUISITION time from ARRIVAL time: delivered-now-but-captured-long-ago remains stale.
- Validate freshness per source and maximum configurable observation age.
- A conservative heuristic can use r_i = k * sigma_i + v_max * age_i (meters) with explicit assumptions; do not portray this as a proven probabilistic confidence guarantee.
- Bound uncertainty growth and reject excessive uncertainty even if widening tolerances would otherwise make two sources appear to agree.
- Compare orientation using a separate documented angular tolerance or angular uncertainty, rather than silently treating radians as meters.
- Never let large uncertainty trivially cause a spatially contradictory set of measurements to be accepted.

D. THREE-SOURCE SPATIAL CONSISTENCY
For each evaluation, validate exactly one observation from each required source for the same active epoch and defined measurement event/window. Transform all poses into the same frame before comparison.
- Healthy: required sources are valid, fresh, epoch-consistent, within uncertainty limits, and mutually spatially consistent.
- Single-outlier candidate: two independently modeled sources agree but the third clearly disagrees. Identify this only as a **hypothesis supported by measurements**, not definitive sensor root-cause proof. For MVP, authorization still HOLD.
- Ambiguous: three-way disagreement, insufficient evidence, two corrupted sources, or an unobservable/common-mode failure. HOLD whenever the verifier can identify insufficient evidence. Do not assert that common-mode faults are detectable by this scheme when all channels remain mutually consistent.
- If a required stream stops or becomes invalid, HOLD. Never authorize based merely on two healthy sources when three are required by the policy.
- Record actual residuals, tolerances, observation ages, epochs and reason codes in the returned evidence, not invented explanatory text.

E. EXPLICIT STATE MACHINE AND MOTION AUTHORIZATION
Implement state: INIT, VERIFIED, HOLD_FAULT, HOLD_STALE, HOLD_AMBIGUOUS, REVALIDATING.
- Startup default is HOLD, with no motion authorization.
- Only a successful current verification for the active, valid epoch may lead to VERIFIED.
- Any stale/malformed/missing/epoch-mismatched input, invalid configuration, impossible age calculation, or inconsistent reference must produce an appropriate HOLD.
- After a fault/hold, simple arrival of a new packet or a one-off clean sample must not silently resume motion. Require explicit revalidation, generation of a new authorized epoch via controlled verifier API, and a configurable number of qualifying *new* independent observation sets.
- The old epoch's observations, previous allow decisions, or old motion commands may NEVER authorize movement under a new epoch.
- Provide a function that evaluates ProposedMotion against the current state and exact epoch/command identity. Authorization should be short-lived or scoped to a single matching proposed command, not an infinitely reusable "ALLOW" boolean.
- Make duplicate command reuse and invalid command ordering fail closed.
- The API must be usable by a future QNX IPC safety service with no GUI dependency.

F. EVIDENCE + DETERMINISTIC CLI
Implement a small Windows host CLI that loads a finite set of human-readable scenario fixtures or explicit records, uses an injected clock, and prints decisions with state, authorization, reason, source diagnosis, residuals/age, and epoch.
- Output deterministic JSON Lines or CSV with a stable schema; document fields and units.
- Do not include or leak simulator ground truth into the verifier API/decision.
- Log reasons for refusals, not only success states.
- Handle invalid fixture input gracefully with nonzero exit status and no fabricated decisions.

G. REAL AUTOMATED TESTS — AT LEAST 35 DISTINCT, MEANINGFUL ASSERTIONS/CASES
Create independent test cases for at least:
  1. SE(2) identity, rotation, translation, composition, inversion and known camera-world conversion;
  2. normal agreement, modest independent noise, valid rotation near +/-pi, and correct orientation residuals;
  3. single tracker registration shift, encoder outlier, anchored-reference outlier, and three-way disagreement;
  4. two contradictory faults, missing stream, occlusion/invalid measurement, single source frozen while others advance;
  5. stale capture but recent delivery, actual fresh capture, future capture, age arithmetic overflow or underflow;
  6. wrong epoch, old-epoch replay, source restart, out-of-order sequence, duplicate sequence, duplicate source;
  7. NaN/Inf pose, invalid uncertainty, unsupported enum/schema, malformed frame/config, null input;
  8. state transitions including INIT->VERIFIED, fault->HOLD, explicit REVALIDATING, insufficient recovery samples, valid recovery, stale-epoch refusal;
  9. command authorization for exact epoch/id, repeated command rejection, expired/stale permission refusal, no motion while HOLD;
  10. correlated/common-mode offset showing the fundamental observability limitation: do not fabricate detection where information is insufficient;
  11. deterministic repeatability from identical fixtures and timestamps, including equal serialized outputs.

Every passing case must assert a meaningful expected property, state or decision. Avoid padding the count with duplicate trivial tests. Use precise failure messages. Add at least one adversarial test that the verifier cannot solve, with an honest documented limitation. Do not modify tests solely to make the current implementation pass.

Build and run tests with the existing verified Windows paths:
- MinGW GCC strict C11;
- MSVC strict warnings;
- MSVC AddressSanitizer if available;
- QNX x86-64 cross-compile of the portable library/test binary, if feasible without pulling Prompt 2 into scope.

Since the QNX guest is already running and SCP/SSH were previously verified, if practical, deploy and execute a portable core self-test binary *inside the actual QNX guest* and save the true output and exit status. This is a bonus portability verification, not an excuse to start native IPC. Do not claim it passed unless observed. If it is blocked, explain why, while preserving host test evidence.

H. DOCUMENTATION + HONEST PHASE GATE
Write docs/ALGORITHM.md covering:
- Coordinate frames, units and SE(2) equations;
- Data protocol and validation;
- Acquisition vs arrival timestamps and assumed clock domain;
- Uncertainty heuristic, configuration and its limitations;
- Spatial consistency tests, outlier-hypothesis rule, ambiguity and correlated/common-mode faults;
- State diagram, authorization and recovery/revalidation guards;
- A minimal worked example of a registration shift, using actual test input/decisions;
- Explicit separation of software simulation from clinical certification or physical robot validation.

Update docs/TEST_PLAN.md, docs/DECISIONS.md, docs/STATUS.md and README with verified build/test instructions, not aspirational claims. Preserve Prompt 0 evidence and guest setup. Put any new genuinely captured output in evidence/ or an appropriately ignored build directory, with environment labels and no secrets.

BEFORE FINISHING
- Inspect git diff and status. Do not overwrite unrelated work.
- Do a clean host build/test, not only incremental cached tests.
- If an algorithmic invariant fails, report the failure and fix it before declaring completion.
- Re-run the original 9 SE(2) tests or demonstrate their coverage survives.
- Do not introduce external AI, ROS 2, cloud services, a UI framework, or proprietary files.
- Do not publish QNX performance benchmarks without confirming the license terms. Performance claims are NOT this phase's goal.

FINAL RESPONSE FORMAT
1. Files created/modified and major interfaces
2. Exact commands executed and toolchain/compiler versions
3. Host test totals and sanitizer status
4. Actual QNX cross-build/guest test status, with evidence if executed
5. Example real decision logs for healthy/fault/ambiguous/revalidation cases
6. Explicitly demonstrated limitations (especially common-mode faults)
7. Any blockers and known weaknesses
8. Clear PASS / PARTIAL / BLOCKED for Prompt 1 and readiness for Prompt 2

STOP HERE. Do not implement native QNX message passing, closed-loop virtual motion, scenarios/baseline benchmarking, or the React dashboard. Those are later prompts. Begin implementation now.
```
