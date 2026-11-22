# FRAMELOCK-X architecture

Prompt 3.3 retains three separate QNX Neutrino processes. The actual synchronous graph is below. Each arrow points from the sender to the receiver of a native request. Replies return along the same edge.

```mermaid
flowchart LR
    C["framelock_ctl (QNX)"] -->|scenario and tick| S["framelock_sensor_sim"]
    C -->|read-only pose| M["framelock_motion_sim · proposal and display client"]
    C -->|read-only status| V["framelock_safety · verifier and sole pose authority"]
    S -->|step trigger| M
    S -->|pose snapshot, observations and explicit recovery| V
    M -->|exact transaction proposal| V
```

Windows builds and deploys the QNX executables over SSH/SCP. Native service messages stay inside QNX. The sensor waits for each step before sampling the next committed pose. Safety has no outbound calls to either simulator. Further details and the message schema are in [IPC_DESIGN.md](IPC_DESIGN.md).

## Planned system expansion

```mermaid
flowchart LR
  subgraph Guest["QNX 8.0 virtual target"]
    Sim["framelock_sensor_sim<br/>A, B, C capture and faults"]
    Safety["framelock_safety<br/>native channel, verifier and authoritative pose"]
    Motion["framelock_motion_sim<br/>proposal and display"]
    Gateway["framelock_gateway<br/>telemetry and scenario requests"]
    Sim -->|"MsgSend observations"| Safety
    Motion -->|"MsgSend exact motion proposal"| Safety
    Sim -->|"authoritative pose query"| Safety
    Gateway -->|"bounded scenario requests"| Sim
    Gateway -->|"status and revalidation requests"| Safety
  end
  subgraph Host["Windows host"]
    UI["Dashboard or QNX CLI observer"]
    Eval["Replay and evaluation"]
  end
  UI <-->|"telemetry and requests"| Gateway
  Safety -->|"decision event log"| Eval
  Sim -->|"separate experiment truth log"| Eval
```

Solid requests inside the guest are client-to-server. The safety server owns its QNX channel via `ChannelCreate`; clients attach via `ConnectAttach`. The server uses `MsgReceive` and replies via `MsgReply`. The motion service submits proposals over synchronous IPC. Safety commits the virtual pose and then replies with the completed transaction.

Use bounded send and reply waits via QNX `TimerTimeout` and monotonic timestamps. Validate actual packet length, layout, versions, enum ranges and sender association before parsing. Dispatch pulses independently of normal messages, and give each valid receive ID a bounded reply or error path. Keep safety evaluation deterministic and free of synchronous outbound calls. Bound telemetry queues, keep exporting and scenario control off the evaluation path, and discard or coalesce telemetry under load. Track drops and timeouts. Document observed priorities and privileges in the guest integration stage.

Loss of contact stops new submissions. A transaction reply failure leaves the outcome unknown until an authoritative status read reconciles it. The bridge can request scenarios and revalidation. It has no motion authorization role, and the safety loop continues when the host disconnects. The fallback uses a QNX terminal and JSONL evidence. Host telemetry labels connection and replay state explicitly.

## Preliminary wire semantics

Specify field widths, endianness, maximum payload and version rules before implementation. A C struct layout is an in-process representation. Validate and decode wire fields before using them.

| Message | Fields and semantics |
|---|---|
| Header | Version, type, payload length, active registration epoch and producer session ID. Integer IDs and epochs are 64-bit, nonzero and scoped to a safety boot/session. Unknown versions, invalid sender/message types and excessive lengths reject |
| Observation | Header, source ID A/B/C, frame ID WORLD/CAMERA, unsigned increasing sequence per source session, acquisition monotonic timestamp in ns, x and y in m and heading in rad, position and heading deviations in m/rad, flags for pose valid, tracking loss and reference fit status, optional geometry residual in m with explicit presence flag |
| Proposed motion | Header, unique command sequence per motion session, relative displacement in m/rad, request capture time and expiry in guest monotonic ns. Check numeric, velocity, session and time constraints |
| Decision | Schema version, echoed motion session, command sequence and epoch, safety state, ALLOW/HOLD, stable reason code, readable explanation, evaluation timestamp and expiry in guest monotonic ns. Include source evidence, residuals, observed ages, and conditional outlier hypothesis when available |
| Experiment event | JSONL with schema version, clock domain and monotonic ns, epoch/session, event type and unit-suffixed observation/decision fields. Latent pose and injected fault truth are evaluation-only records |

Known reasons include initialization, all sources eligible and consistent, source missing, capture stale or future, sequence invalid, epoch/session mismatch, invalid measurement, uncertainty excessive, reference fit invalid, probable isolated outlier, ambiguity, deadline missed, and revalidation in progress.

## State transitions

| Transition | Guard |
|---|---|
| INIT to VERIFIED | Initial registration and source sessions are established and fresh eligible observations mutually agree |
| Any evaluating state to HOLD_STALE | A required source is missing or expired, or the verification deadline cannot be met |
| Any evaluating state to HOLD_FAULT | Malformed observation, invalid registration/session, nonqualifying validity or geometry, or a conditional isolated outlier |
| Any evaluating state to HOLD_AMBIGUOUS | Available spatial evidence disagrees without sufficient independent agreement to isolate a source |
| HOLD states to REVALIDATING | Explicit request accepted, prior grants invalidated, and new registration epoch started |
| REVALIDATING to VERIFIED | New sessions enrolled, fresh qualifying observations captured in the new epoch, all pairs agree, and revalidation explicitly completes |
| REVALIDATING to HOLD state | Revalidation fails or times out |

On safety process loss the client cannot effect a pose update. A restarted service loads the last committed record, starts in INIT under a new instance identity, and requires explicit registration revalidation. A completed reply acknowledges an already committed step. An interrupted reply requires an authoritative snapshot before the next proposal. See [transaction and restart semantics](IPC_DESIGN.md#authoritative-transaction-and-restart).
