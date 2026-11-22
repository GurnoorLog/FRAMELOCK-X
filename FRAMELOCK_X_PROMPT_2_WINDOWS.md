# FRAMELOCK-X — Prompt 2: Native QNX IPC and Closed-Loop Virtual Motion

**For Codex, inside the existing Windows 11 `QNX_hack` repository. Execute Prompt 2 ONLY.** This is the Windows/QNX VirtualBox-specific continuation of `FRAMELOCK_X_CODEX_BUILD_PROMPTS.md`, adapted to the actual verified Prompt 0 and Prompt 1 results. No physical robot, medical device, actuator, or real-world motion control.

```text
# FRAMELOCK-X — PROMPT 2
# Native QNX 8.0 IPC, Three Real Processes, and Fail-Closed Simulated Motion

ROLE
Act as the senior QNX real-time systems engineer, robotics simulation engineer, and adversarial test engineer. Produce and execute real source code and repeatable integration tests. Your purpose is to turn the already-working portable FRAMELOCK-X verifier into a genuinely functioning multi-process QNX 8.0 system. Do not merely create a plan, mocks, or screenshots.

SOURCE OF TRUTH — READ FIRST
Read, in full, as applicable:
- FRAMELOCK_X_CODEX_BUILD_PROMPTS.md (especially master contract and Prompt 2)
- FRAMELOCK_X_PROMPT_1_WINDOWS.md if present
- docs/PROJECT_SPEC.md
- docs/ARCHITECTURE.md
- docs/DECISIONS.md
- docs/STATUS.md
- docs/ALGORITHM.md
- docs/QNX_SETUP.md
- docs/TEST_PLAN.md
- core/verifier.h, core/verifier.c and all dependencies
- core/se2.h, core/se2.c
- tests, tools and existing CMake / build scripts
- evidence/prompt1-qnx.txt and relevant Prompt 1 replay evidence

Preserve the actual existing verifier API, its state machine, current source/epoch/sequence semantics, and test results. If the existing code differs from assumptions here, resolve that by inspecting code and documenting the smallest correct integration adaptation; DO NOT rewrite or weaken the proven verifier to fit an arbitrary IPC design.

KNOWN VERIFIED ENVIRONMENT (RECONFIRM BEFORE USE)
- Windows 11 x86-64; use the CURRENT QNX_hack repository, not an invented Linux path.
- QNX SDP 8.0 tools installed at the path documented in docs/QNX_SETUP.md (previously %USERPROFILE%\qnx800); qcc -Vgcc_ntox86_64 and QNX x86-64 ELF inspection passed.
- The QNX 8.0.0 x86-64 guest is named framelock-qnx8 in VirtualBox 7.2.22 on Windows, running through Windows Hypervisor Platform/NEM.
- Windows localhost SSH/SCP forwarded to the guest at 127.0.0.1:22280, with documented AES-CTR, HMAC and keyboard-interactive negotiation. Read docs/QNX_SETUP.md; don't print or hardcode passwords.
- Prompt 1: 66/66 named verifier cases executed successfully in the real QNX guest; Windows MinGW, MSVC, and MSVC ASan suites each passed; replay proved fault HOLD, ambiguity HOLD and explicit recovery.
- Fundamental LIMITATION: three consistent but jointly shifted sensor readings can authorize movement. Two correlated faulty sensors can implicate the healthy sensor. Preserve these demonstrated limits in all reporting.

GOAL AND ACCEPTANCE GATE
Implement and RUN these separate processes on the REAL QNX guest:
  framelock_safety       — QNX-native authoritative verification + authorization service
  framelock_sensor_sim   — QNX-native deterministic generator of three synthetic observation streams
  framelock_motion_sim   — QNX-native sole owner of a simulated 2D pose; advances it ONLY on a verified, exact, fresh authorization

End-to-end evidence must show:
1) NORMAL: accepted observations -> exact authorized virtual movement -> pose changes.
2) FAULT: inject optical/camera registration shift -> safety HOLD -> pose stops changing despite proposed commands.
3) RECOVERY: new epoch, required qualifying fresh observations, explicit revalidation completion -> subsequent NEW valid commands move again.
4) SERVICE FAILURE: kill or stop the safety service while motion simulator runs -> subsequent movement does not occur; transport errors fail closed.
5) Ambiguous or missing observations never result in motion.
6) Three independently launched QNX processes, genuine native QNX IPC shown in code and running guest evidence.

Do not begin Prompt 3's full baseline/experiment research or Prompt 4's dashboard. A minimal QNX CLI and JSONL logs are required; graphics and host networking gateway are not.

PHASE A — INSPECT AND FREEZE CONTRACTS
Before editing, produce a concise internal design note in docs/IPC_DESIGN.md:
- The exact existing verifier functions and data structures to reuse.
- One clear owner for the simulated robot pose (motion_sim only). No other process or host tool can directly set it.
- Simulator ground truth exists ONLY inside the scenario/sensor-generation side. It must never be passed as a truth flag or ground-truth pose to safety/verifier decision functions. Measurements are allowed inputs; truth labels are not.
- Define how synthetic sensor observations follow the LAST CONFIRMED simulated pose without cheating. If an additional QNX-native telemetry connection from motion_sim to sensor_sim is needed, define it explicitly; it must not give sensor_sim the right to move the robot. Design a bounded, noncircular synchronous IPC graph. Alternatively, use a documented asynchronous snapshot mechanism with a single writer and verifiable timing. Do not create two independently integrating, diverging robot poses.
- Define exactly when the motion simulator applies a step relative to the authorization request/reply.
- Show an IPC direction/call sequence diagram including startup, normal tick, fault, recovery, and safety crash.
- Identify nonblocking operations, bounded blocking calls and their maximum durations.
- State required clocks (QNX CLOCK_MONOTONIC inside guest), message ordering, source/registration epochs, and shutdown behavior.

IMPORTANT: The logical direction sensor -> safety -> motion is NOT the literal IPC graph. Motion MUST request an authorization directly from the safety service; safety replies, it does not synchronously call motion. Explain this precisely.

PHASE B — REAL QNX WIRE PROTOCOL
Add a small versioned protocol in qnx/ (e.g. qnx/ipc_protocol.h plus transport helpers):
- Explicit protocol/version and message type identifiers.
- Reserved QNX system message range must be avoided for named-channel user messages (type field > _IO_MAX).
- Fixed-width integer fields, explicit byte lengths, bounded payload size, stable source IDs, frame ID, epoch, monotonic timestamp, command ID/sequence, decision reason, requested virtual delta and any returned authorization expiry.
- Deliberate wire format. Do NOT assume a C struct's implicit padding is portable between Windows and QNX. If both ends are specifically QNX x86-64, document this restricted scope and still explicitly validate sizes, enum values and lengths. Prefer encode/decode helpers or fixed documented layout with compile-time assertions.
- Validate every incoming request BEFORE passing it to verifier API: schema, type, length/truncation, allowed enum, source, finite numbers, epoch, sequence, payload bounds.
- A malformed request must yield a safe error/HOLD, never an allow or crash. Return a meaningful status and log a sanitized reason.
- Distinguish protocol errors from valid HOLD decisions. Define whether authorization is one-shot; prevent reply reuse, old-epoch replay and duplicate command IDs.
- Ensure the QNX receive buffer can also hold a struct _pulse.

PHASE C — framelock_safety SERVER
Use QNX's genuine native IPC facilities: ChannelCreate/MsgReceive/MsgReply with actual per-process connections. For easy service discovery, name_attach/name_open is acceptable because name_attach creates a named QNX channel; document that choice. Do NOT replace native IPC with TCP sockets, Windows pipes, mock functions, or a JSONL file.

Implement:
1. Service startup in INIT/HOLD, never implicitly VERIFIED.
2. Observation updates from sensor_sim, using the existing C11 verifier with QNX monotonic guest timestamps.
3. Exact-command authorization requests from motion_sim. Evaluate CURRENT sensor freshness/epoch/state at authorization time, not merely a previously cached ALLOW bit.
4. Explicit recovery API that cannot bypass the verifier: new registration epoch, qualifying NEW observations, and explicit completion according to the already-tested Prompt 1 state machine. Separate recovery control from authorization.
5. Read-only status/diagnostics request, returning real state and last reason. Include age, epoch and command ID where available.
6. Safe handling of rcvid: >0 message -> validate and reply OR MsgError on all request paths; rcvid==0 pulse -> classify/handle, NEVER MsgReply; rcvid<0 -> handle errno. Handle disconnect/unblock pulses as documented.
7. Fail-closed behavior on malformed requests, invalid data, any error in the underlying verifier and process startup.
8. Bounded receive or timer-based maintenance where needed; stale observations must remain stale even if no sensor messages arrive. Handle stale data at the time of any authorization.
9. Logging of actual QNX decisions as structured JSONL to stdout or files in a disposable writable directory, with deterministic identifiers and an environment label. Do not claim that logs alone prove separate process IPC: prove the processes and code path.
10. Ensure repeated startup/restart cannot silently reuse a previous process's registration epoch or old authorization.

Study installed QNX 8.0 headers and official 8.0 docs if a detail is ambiguous, especially name_attach(), MsgReceive(), MsgReply(), MsgError() and pulses. Do not infer API behavior from Linux.

PHASE D — framelock_sensor_sim PROCESS
A separate QNX executable, not a library linked into safety.
- Generate three independently modeled observation sources with deterministic seed(s), explicit units, sequence/epoch, timestamp of ACQUISITION and noise assumptions, at a manageable reproducible rate (e.g. 20 Hz, configurable).
- Actual QNX IPC sends observations (one per source or an explicitly documented complete observation-set packet) to safety. An observation packet must not smuggle truth labels into the safety service.
- Provide a small, deterministic fault mode for optically shifted registration, plus healthy mode and a recovery/new-epoch sequence for the required end-to-end test.
- If an operator-facing QNX CLI is used to select scenarios, it must be a test/scenario request to the simulator; it must not directly override safety decisions or mutate motion pose.
- No sleep/wait logic that uses wall-clock time for safety freshness. Every source observation uses CLOCK_MONOTONIC capture timestamps from the QNX guest.
- Handle safety-service disconnects without spinning uncontrollably or losing error evidence.
- Make it possible to reproduce exactly which scenario and seed generated a given run.

PHASE E — framelock_motion_sim PROCESS
A separate QNX executable that is the SOLE MUTATOR of virtual pose.
- Maintain a simulated 2D position/orientation, initialized to a documented safe pose.
- Propose bounded finite virtual increments; no motors, actuators, hardware drivers or medical equipment control.
- For EVERY update, request authorization from safety over actual QNX native IPC. A successful MsgSend transport status alone is not authorization: check response type, schema, exact epoch/command/sequence, decision ALLOW, one-use nature, validity expiration and local monotonic time.
- Only if the reply affirmatively authorizes THIS exact command may pose change. Consume the permission once. NO background motion integration without permission; NO host UI path that writes pose.
- Before applying a step, revalidate reply expiry using the same guest monotonic clock and fail safely if time expired.
- If safety is missing, crashed, times out, replies malformed/late/ambiguous, or returns HOLD: keep pose unchanged and log cause. Do not cache previous ALLOW.
- Configure bounded IPC SEND and REPLY waits using QNX TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, ...) immediately before MsgSend; use appropriate SIGEV_UNBLOCK and check actual documented semantics. Do not introduce circular synchronous waits.
- Handle reconnect/restart safely: reset local connection, discard old authorization information and require fresh validation. Mark state as HOLD until new valid epoch evidence is obtained.
- Emit a monotonically ordered structured log of proposed motions, allowed/rejected requests and *actual applied virtual pose*.
- Include a read-only pose status/query path for the test harness if practical, without allowing a pose-writing bypass.

IMPORTANT: A safety process can crash just after a valid reply; already committed motion cannot be undone. The safety-failure test must correctly assert that NO NEW motion occurs after subsequent requests fail, not that an earlier authorized move is retroactively reversed.

PHASE F — WINDOWS/QNX BUILD, DEPLOY, AND RUN
1. Keep existing Windows host build/tests intact. Use existing qnx environment bootstrap and qcc -Vgcc_ntox86_64 configuration from tools/ and docs/QNX_SETUP.md.
2. Implement reproducible Windows-oriented tools, e.g. tools/build-qnx-ipc.cmd and tools/deploy-qnx-ipc.ps1, or appropriately extend existing scripts. Use documented real paths, no hardcoded usernames/passwords.
3. Build three independent QNX x86-64 executables and any shared C11 static library as appropriate. Verify each resulting ELF with SDK readelf, using its expected QNX runtime interpreter.
4. SSH/SCP to the existing running VirtualBox guest using documented supported options. Verify guest identity before deploying. Do not overwrite proprietary target files.
5. Use a contained guest working directory for FRAMELOCK-X. Start services in correct order and record their PIDs. Prove the three running PIDs correspond to three executables. Implement a controlled stop/cleanup that does not kill unrelated processes.
6. Test each service with a minimal direct native IPC request before full scenario runs.
7. Integrate with existing CMake/CTest and CI for PORTABLE modules only; QNX-only APIs must be compiled using QNX toolchain and run on real guest, not silently mocked for Windows.
8. Preserve the existing QNX hello smoke binary and verifier test as regressions.
9. Don't install or upgrade major tooling or change system configuration without authorization. Do not modify firmware, host security features or license state.

PHASE G — ACTUAL QNX END-TO-END TESTS
Use real guest execution, and save both commands and raw outputs. Tests MUST validate final pose numerically, not just text stating ALLOW/HOLD. At minimum:
T1: Fresh three-source agreement -> VERIFIED; exact motion command authorized; pose advances by the expected finite increment.
T2: Camera registration shift of a known magnitude above tolerance -> HOLD_FAULT; subsequent proposed motions are denied; actual pose remains identical over multiple ticks.
T3: Explicit new epoch and required fresh observation sets -> REVALIDATING -> VERIFIED; new exact command authorizes movement, old epoch/old command does not.
T4: Three-way disagreement or missing/stale source -> HOLD; actual pose never advances while HOLD.
T5: Kill or stop framelock_safety while motion_sim continues proposing commands -> next requests timeout or fail, motion remains stationary; no cached ALLOW is reused.
T6: Malformed/short/wrong-version native IPC packet -> safe rejection, no crash, no authorization.
T7: Duplicate/expired command or reply and previous epoch -> rejected, no movement.
T8: Restart safety -> INIT/HOLD, old credentials/epoch cannot authorize, no motion until proper revalidation.
T9: Repeat one seeded scenario twice in fresh, equivalent starting states; assert deterministic logical decision/pose sequence. Do not demand exact OS scheduling interleavings.

If any tests above cannot be fully automated, document a repeatable manual guest command and exact observed output, explicitly mark automation status, and do not report it passed without execution.

Test no-safety and timeout behavior without relying solely on a fake client. A deliberately stalled safety server test is desirable but optional if it creates substantial schedule risk.

PHASE H — EVIDENCE + DOCS
Update, at minimum:
- docs/IPC_DESIGN.md (architecture, ownership, one-way/cyclic call graph analysis, real APIs, request/reply contract, timeout semantics, restart behavior)
- docs/ARCHITECTURE.md (real QNX processes and guest data flow)
- docs/TEST_PLAN.md (native IPC E2E, no bypass)
- docs/DECISIONS.md (design choices and tradeoffs)
- docs/STATUS.md (true status, toolchain, results, blockers)
- docs/QNX_SETUP.md (exact Windows+VirtualBox deploy/run/reproduce commands)
- README.md (reviewer-friendly 5-minute QNX reproducer, accurate prerequisites and caveats)
- evidence/prompt2-qnx-ipc.txt (actual guest transcript, process list, test commands, exit codes)
- evidence/prompt2-e2e.jsonl (actual recorded decision and pose events, NOT hand-written example data)

Avoid copying SDK files, VM images, proprietary QNX source, passwords, certificates, host keys, account identifiers, private paths or other secrets into the public repo. Give reproducible instructions instead.

Run the previous Windows suite, the QNX portable verifier suite, and the QNX smoke executable again to catch regressions, if practicable. Record exactly which checks were and were not rerun. Do not claim GUI, AI decision making, clinical safety, regulatory compliance, or hard real-time timing guarantees.

REQUIRED FINAL REPORT
1. Files created/changed with key interfaces.
2. Diagram of actual IPC graph and explicit pose ownership.
3. Exact QNX cross-build versions, build result and ELF inspection.
4. Guest details and evidence of three distinct running QNX processes.
5. Real native IPC request/reply evidence.
6. E2E test matrix T1–T9, PASS/FAIL/BLOCKED, with observed numerical pose before/after and logs.
7. Crash/timeout/reconnect behavior and any unresolved race conditions.
8. Regression results on Windows and QNX.
9. Scientific limitations: correlated/common-mode errors, temporal heuristics, synthetic independence, VM scheduling.
10. Exact blocker(s) if any; Prompt 2 PASS/PARTIAL/BLOCKED and readiness for Prompt 3.

STOP CONDITIONS
- If QNX guest access fails, do not substitute Windows execution for real QNX evidence. Finish what is testable and report BLOCKED.
- If virtual pose can move without a current valid authorization, STOP, fix the bypass and rerun the end-to-end test before claiming PASS.
- If the server times out or crashes, no new motion must be permitted; avoid reusing stale ALLOW decisions.
- If tests show a limitation or a false grant, preserve the evidence and fix real implementation errors without manipulating expected outputs.
- Do not start Prompt 3 benchmarks/baselines or Prompt 4 dashboard.
- No physical devices or production medical system control.

Begin actual implementation now.
```

## Official QNX 8.0 documentation references

- [Native message-passing architecture](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.getting_started/topic/s1_msg_Architecture_and_structure.html)
- [name_attach() and named server examples](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/n/name_attach.html)
- [name_open()](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/n/name_open.html)
- [MsgReceive() and rcvid/pulse semantics](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/m/msgreceive.html)
- [MsgSend() and blocking states](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/m/msgsend.html)
- [TimerTimeout() for bounded send/reply](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/t/timertimeout.html)

## Milestone acceptance

Prompt 2 is complete only when three genuinely separate QNX guest processes communicate using QNX-native IPC, the motion simulator demonstrably changes pose only after an exact fresh authorization, and injected faults/restarts/unavailable safety service stop **subsequent** simulated motion. QNX output, numeric pose changes, and test command transcripts must be captured as evidence.
