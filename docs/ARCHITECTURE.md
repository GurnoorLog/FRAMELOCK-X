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

## Local workbench

```mermaid
flowchart LR
  subgraph Host["Windows host"]
    Browser["Browser · Live / Replay / Offline"]
    Gateway["Loopback Python gateway"]
    Replay["Native JSONL recording and frozen comparison"]
    Browser <-->|HTTP status and allowlisted scenarios| Gateway
    Gateway --> Replay
  end
  subgraph Guest["Isolated QNX 8.0 guest"]
    CLI["QNX command client"]
    Sensor["Sensor and captured observations"]
    Motion["Motion proposal client"]
    Safety["Safety and authoritative pose"]
    CLI --> Sensor
    CLI --> Safety
    Sensor --> Motion
    Sensor --> Safety
    Motion --> Safety
  end
  Gateway -->|Pinned SSH| CLI
```

The gateway invokes only supported simulator actions. The adapter refreshes observations while idle without submitting motion. A lost transaction reply remains unresolved until a successful authoritative status read. The portable replay uses its own virtual clock. Captured guest recordings use the guest monotonic clock.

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

## Optional independent spatial witness

The witness-enabled sensor simulator generates three ranges to surveyed landmarks in a separate frame, before applying registration faults to encoder, optical, and reference observations. The safety service receives the range packet over native QNX IPC and evaluates it in the portable verifier. Only the safety service commits the simulated pose. The dashboard and host gateway submit simulator requests and display native decisions. The original three-source pipeline remains the default. See [Prompt 4.1 witness report](PROMPT4_1_WITNESS_REPORT.md).
