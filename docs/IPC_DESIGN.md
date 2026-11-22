# Native QNX IPC design

Prompt 3.3 moves the authoritative simulated pose from the Prompt 2 motion process to the safety service. Safety owns the verifier and pose and serializes both on one native channel thread. Motion builds proposals and presents snapshots. The sensor uses the authoritative status snapshot to generate measurements and submits those observations without scenario labels.

```mermaid
sequenceDiagram
    participant C as QNX CLI
    participant S as sensor_sim
    participant M as motion_sim
    participant V as safety
    C->>S: Tick
    S->>V: Status and authoritative pose
    V-->>S: Snapshot and epoch
    S->>V: Complete observation set
    V-->>S: Observation decision
    S->>M: Propose one step
    M->>V: Status for identity and reconciliation
    M->>V: Exact transaction proposal
    alt Accepted with current evidence
        Note over V: Stage pose, consume, rename to commit
        V-->>M: Completed command and resulting pose
    else Rejected
        V-->>M: HOLD with unchanged pose
    else Interrupted reply
        Note over M: Outcome unknown until authority is read
    end
    M-->>S: Transaction outcome or last-known display
    S-->>C: Outcome and pose status
```

Safety makes no synchronous callbacks. Only the sensor PID can request observation and recovery mutations, and only the registered motion PID can submit a proposal. The UI can request scenarios, ticks and read-only snapshots through the existing interfaces.

Use local `ChannelCreate(_NTO_CHF_DISCONNECT)` and `ConnectAttach`/side-channel connections. Small atomically published endpoint files in the private guest run directory contain PID/chid for discovery. All service traffic uses `MsgSend`, `MsgReceive`, and `MsgReply`. `MsgError` rejects malformed messages or unauthorized senders. Kernel sender PID binds mutating messages to the launched peers. Startup order is sensor, motion with sensor PID, then safety with sensor and motion PIDs. No step is sent until readiness is checked or the sensor's periodic timer triggers. Endpoint files alone confer no grant.

Each send arms `TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, SIGEV_UNBLOCK)` immediately before `MsgSend`. Individual safety calls use 20 ms, sensor-to-motion sends 120 ms, and the CLI uses 250 ms for nested operations. Receive waits use a bounded timeout. The channel deliberately omits `_NTO_CHF_UNBLOCK`, which otherwise delegates a received request's unblock to the server. Disconnect pulses release server-side connections. No pulse is treated as a request. Bounds are configured kernel timeouts subject to timer granularity and VM scheduling. Endpoint discovery uses local regular files and does not synchronously call another application service.

Use one guest-wide `CLOCK_MONOTONIC` domain. Safety stamps receipt and evaluation. IDs, epoch and sequences are unsigned, strictly ordered in their respective sessions. Safety persists an issued block of epochs per test run directory. A restart advertises a different block, remains INIT/HOLD despite healthy samples, and requires a controlled revalidation in a further new epoch. The scenario controller cannot send a direct ALLOW. Old epoch, session and payload are checked against the live service.

## Authoritative transaction and restart

A proposal carries the exact epoch, motion session, command ID, creation time, exclusive expiry, duration and local-frame delta. Safety validates the envelope, sender and current registration, authorizes against the portable verifier, stages the pose and identity in `safety.pose.new`, then consumes the exact command against a fresh monotonic reading. A failed check or failed stage leaves the committed record untouched. A same-session repeated or out-of-order ID is denied. A previous epoch or session is denied even after restart.

The commit point is the successful same-directory rename to `safety.pose`. The authoritative channel serializes status reads with this operation. The deadline is checked immediately before issuing the rename. The filesystem call and scheduler impose no demonstrated hard upper latency bound. The completed reply carries the already committed pose, exact echoed proposal, last committed identity and a monotonic sample taken just after rename. No receiving process applies a delta from the reply.

If the authority is unavailable before submission, the client reports unavailable. A failed or invalid transaction reply is an unknown outcome. The motion process shows its last-known display pose with that flag and obtains a serial authoritative status snapshot before submitting any further proposal. The snapshot reports the last committed identity and pose, so it reconciles a lost reply in the single-client, serial transaction model. A commit followed by process exit keeps its effect. A death before the rename leaves the old record. On restart, the new service loads the complete record and creates a new epoch block. It blocks movement until next-epoch explicit revalidation succeeds. A missing or invalid record on restart blocks startup. An operator must explicitly start a new simulation in a new private directory to reinitialize. The staging file is never consumed as a recovered record.

This is a process-crash recovery model on the retained guest and trusted private filesystem. It has no power-loss durability or storage-corruption guarantee.

The starter scope trusts other programs under the same guest UID and the private run directory. PID checks are local role checks, not a hostile same-UID security policy. Stop only the PIDs launched by the run harness. Preserve logs and epoch allocation data. [QNX message passing](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.getting_started/topic/s1_msg_Architecture_and_structure.html), [TimerTimeout](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/t/timertimeout.html)

## Protocol version 2

The [wire definitions](../qnx/ipc.h) restrict the build to little-endian QNX x86-64. The header is an unsigned 16-bit type, 16-bit version, and 32-bit byte count. Types start at `0x5200`, above the QNX-reserved `_IO_MAX`. An asserted 8-byte header is followed by 64-bit words. An IEEE binary64 uses its bit pattern in one word. No portable verifier structs travel on the wire. All lengths are exact, with a 392-byte maximum. The receive buffer also holds a QNX pulse.

| Request | Payload |
|---|---|
| STATUS, POSE | No words. Read the authority or sensor state, or the last committed pose |
| OBSERVE | Epoch and count, then 11 words per observation for source, frame, sequence, acquisition ns, pose in m/rad, two deviations, validity and source session. Count 0–3 |
| TRANSACTION | Epoch, motion session, command ID, creation ns, expiry ns, duration ns, and local-frame delta in m/rad |
| BEGIN, FINISH | Current epoch. BEGIN also supplies the proposed camera-to-world pose |
| STEP, CONTROL | Enumerated in-process test action, checked against the allowed roles at the recipient |
| REPLY | State, reason, allow bit, active epoch/session, authority instance, expiry ns, recovery count, oldest accepted observation age ns, possible hypothesis, server PID, pose, transport diagnostic, echoed command, outcome status (known, unavailable or unknown), commit timestamp and last committed identity |

The receiver checks kernel source and copied sizes, expected reply capacity, envelope fields, and payload shape before dispatch. Application-role checks use the kernel PID. The safety boundary rejects illegal field representations before conversion and delegates stateful sequence, capture ordering, epoch and uncertainty checks to the existing portable verifier. An authenticated sensor's malformed batch latches a hold. CLI probes receive application errors through `MsgError`; HOLD is a successfully delivered decision distinct from a protocol error. `MsgReply` sends the actual byte length as its positive status value; the client checks that against the expected envelope. No client treats transport success as a grant.

## Scenario inputs

The sensor uses separate xorshift32 states derived from one positive launch seed. All three sources share the sampled virtual pose and clock. Per-source deterministic noise is bounded at ±0.002 m per coordinate and ±0.004 rad in heading. Reported deviation scales are 0.005 m and 0.01 rad. The known optical fault adds 0.2 m on the camera x-axis. A controlled new registration compensates that accumulated offset. An ambiguous case independently shifts the optical x and reference y by 0.2 m. A missing case sends only two sources. See [test plan](TEST_PLAN.md) for the deterministic fixture.

Manual mode uses a separate native tick request for a repeatable ordering. Periodic mode uses a 50–100 ms scheduled interval between completed ticks. After two qualifying recovery sets, an explicit finish request captures one more fresh set and checks it before requesting completion within the same sensor call. This avoids relying on the time between launching two CLI processes. A tick proposes a local-frame delta of (0.004 m, 0.001 m, 0.002 rad), bounded by a 50 ms virtual command duration. The portable freshness window governs when an update can start. Neither that interval nor QNX timer timeouts demonstrate timing guarantees on the retained VM.

## Witness observations

Optional `W_OBSERVE_WITNESS` uses the existing version 2 header and a distinct exact length. Its 13-word extension encodes packet version, source, frame, calibration, epoch, session, sequence, capture time, validity, uncertainty, and three ranges. Safety stamps receipt time on the receiving end. Legacy message lengths and replies are preserved. The private run directory records the required witness policy, and restart refuses an absent or mismatched record. Start a fresh private directory when moving from pre-witness binaries. See the [validation report](PROMPT4_1_WITNESS_REPORT.md).
