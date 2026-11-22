# Prompt 3.3 authoritative motion transaction

**Verdict: PASS for the tested QNX simulator.** The post-authorization race is corrected by authority ownership. The post-reply exit tests observed a pose committed before the service sent its reply. No client can subsequently apply a delta from that reply.

## Root cause and correction

Prompt 3.2 reproduced a client-side pose write after the safety service exited. Motion held a completed IPC reply with about 15 ms of validity left and independently composed and applied the delta. A liveness probe immediately before that write would still leave a scheduling gap.

Safety now owns the only authoritative simulated pose. Motion sends an exact proposal through synchronous native QNX IPC and displays status or the completed result. The sensor captures against the authoritative status snapshot. Safety validates the enrolled source and motion sessions, registration epoch, freshness, policy and exact command identity. It composes the candidate, stages pose and identity in a same-directory temporary record, then consumes the exact command immediately before publishing.

The commit point is the successful rename of `safety.pose.new` to `safety.pose`. An affirmative reply describes this completed transaction and carries the committed pose and identity. Command `(epoch, motion session, ID)` identifies one step and the entire command payload must match. Expired, malformed, duplicate or old-session proposals cannot commit. A failed candidate or failed publication leaves the previously established pose in place.

## Interruption and restart

Loss of the service before proposal delivery is reported as unavailable. Loss or invalidation of a proposal reply is reported as unknown. Any displayed pose during unknown outcome is last-known. The next submission first reads the serial authority's snapshot, which carries its last committed identity and authoritative pose. A commit can survive a lost reply. Replaying its exact identity within the same session fails command ordering. Replaying it after restart fails the epoch check.

The new safety instance loads the last published record and changes the epoch block. It starts blocked pending explicit new-epoch revalidation, fresh qualifying captures and explicit finish. A missing or invalid record blocks startup and requires an explicit new simulation directory to establish a new origin. The implementation assumes a live guest, atomic rename in the private directory, a single safety writer and serial proposal traffic. Power failure, filesystem corruption, hard upper bounds on rename latency, and real-world safety were outside the validation. Deadline consumption precedes the rename syscall. The recorded post-rename timestamp measures the observed completion time.

## Test coverage

| Requested transaction case | Native evidence |
|---|---|
| T1 healthy exact-once and T8 duplicate | Ordinary T1 and T7 match completed command identity and numerical pose. |
| T2 spatial fault and T3 ambiguity | Ordinary T2 and T4 hold pose on optical disagreement and ambiguous captures. |
| T4 stale input | Instrumented stale acquisition holds pose. |
| T5 exit before proposal and T6 exit after receiving | Instrumented pre-request and crash-reply preserve the previous committed record across restart. |
| T7 commit before lost reply | Instrumented commit-no-reply reports unknown, then reconciles the published pose and identity. |
| T9 restart reconciliation and T10 recovery | Crash tests reject old command and block new motion until explicit recovery. Ordinary T3 and T8 check epoch and authority changes. |
| T11 delayed or interrupted requests | The stalled request passes its deadline before release and produces no late authoritative commit. Post-grant tests distinguish the pre-exit commit from a client-side pose write. |
| T12 ordinary native regression | Existing T1–T9 checker runs on two independent seed-731 trials. |

## Changes and evidence

Implementation changes are in `qnx/ipc.h`, `qnx/ipc.c`, `qnx/framelock_safety.c`, `qnx/framelock_motion_sim.c`, `qnx/framelock_sensor_sim.c` and `qnx/framelock_ctl.c`. The native harness and checker are `tests/qnx-races.sh` and `tests/check_qnx_races.py`. Architecture and IPC diagrams now describe transaction ownership. The JSONL event name `authorization` is retained for the ordinary evidence checker. Its affirmative result means a completed commit under protocol version 2.

The portable verifier, replay and frozen benchmark inputs and results are unchanged. The native movement semantics do not change the historical comparison. Geometry B's classification advantage, common-mode misses, FRAMELOCK-X recovery holds and lack of established specific attribution remain documented.

Local Prompt 3.2 failing transcripts remain in `build/prompt3_2/race/`. The Prompt 3.3 build, ELF metadata, SHA-256 values and guest traces are in `build/prompt3_3/`. The final run directory contains separate ordinary and instrumented artifacts. Each deployment uses the pinned SSH key configuration and creates its own private QNX run directory.

## Fresh validation

| Check | Observed result |
|---|---|
| QNX SDP GCC 12.2.0 cross-build | Ordinary and instrumented IPC executables, verifier and smoke runner built with strict C11. ELF64, x86-64 and `/usr/lib/ldqnx-64.so.2` checks passed. |
| Retained QNX 8.0.0 guest | Three fresh deployments each matched 7/7 SHA-256 digests before execution. SSH exited 0 for all three. |
| Portable guest regression | Smoke passed. Verifier passed 66/66. |
| Ordinary native IPC | T1–T9 passed. The two seed-731 trials matched 32 motion ticks and 70 safety decisions after normalization. Both reached `(0.023969560303, 0.006119888801, 0.012)`. |
| Instrumented native races | 7/7 passed in each of two fresh runs. The normalized decisions and poses matched. |
| Windows | MinGW GCC, MSVC Release and MSVC AddressSanitizer each passed 12/12 CTest entries. |
| Historical benchmark | The frozen Prompt 3 input and output hashes matched the archived manifest. |

In both instrumented runs, death before receipt or before commit left pose at `(0.004, 0.001, 0.002)` across restart. The completed-response and lost-response cases both recovered command 2's authoritative pose `(0.007997992001, 0.002007997995, 0.004)`. The lost-response client reported unknown and displayed the previous pose until reconciliation. Restart rejected an exact replay of command 2, then required explicit recovery before the next commit. The stalled-reply case produced no later commit after the request was released.

### Reproduce

Build ordinary and race artifacts into separate directories using the [QNX setup](QNX_SETUP.md) and the output-directory arguments shown in the [Prompt 3.2 build commands](PROMPT3_2_QNX_REGRESSION.md#evidence-and-reproduction). Deploy with the same pinned identity and `-Build prompt3-qnx` or `-Build prompt3-race`. Use different transcript paths and private guest runs for each repetition. Run these checks from the repository root.

```powershell
$base = 'build/prompt3_3/final'
python tests/check_qnx_e2e.py "$base/ordinary-guest.txt" --jsonl "$base/ordinary-e2e.jsonl"
python tests/check_qnx_races.py "$base/race-a-guest.txt"
python tests/check_qnx_races.py "$base/race-b-guest.txt"
ctest --test-dir build/prompt1-gcc --output-on-failure
ctest --test-dir build/prompt1-msvc -C Release --output-on-failure
ctest --test-dir build/prompt1-asan -C Release --output-on-failure
```
