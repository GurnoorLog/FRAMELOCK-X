# Portable spatial-integrity verifier

## Frames, units and trust boundary

The simulated planar pose uses meters and counterclockwise radians. A and C report in `WORLD`. B reports in `CAMERA`. An enrolled registration holds `T_WORLD_CAMERA` for one epoch. It acts as `p_world = R(theta) p_camera + t`; a camera-frame end-effector pose becomes `T_WORLD_CAMERA * T_CAMERA_END`. In general `T1 * T2 = (R1 R2, R1 t2 + t1)`, and `T^-1 = (R^T, -R^T t)`. Headings are wrapped to `[-pi, pi)` and pair angular residual is `abs(wrap(theta_i - theta_j))`.

The C11 API in [verifier.h](../core/verifier.h) uses version 1 records, fixed-width identifiers, double-precision pose and uncertainty, and caller-owned state. This state is initialized once per trusted authority instance and operated serially. It is mutable by the authority and must stay private to it. Decode and length-check external data before calling. The structs are in-process representations. Source authenticity, cross-process framing, and enforcement by a motion client belong to native integration. Neither input nor evidence includes simulator truth.

Each epoch enrolls A, B, C and the motion source under source-scoped, nonzero session IDs. For each evaluation, supply exactly one record per required source. The verifier checks version, source/frame binding, epoch, enrolled session, capture and receipt times, increasing sequence and capture time, validity flags, plausible finite pose, uncertainty, and optional anchored-fit residual. A degenerate or occluded measurement must be marked invalid by the producer. Reference-fit goodness is metadata supplied by the modeled reference source. The verifier does not independently see landmark geometry.

## Time and uncertainty

Every timestamp and injected `now_ns` is a positive integer nanosecond count in one monotonic domain. Calls can share a timestamp, but time cannot go backwards. A capture must be after epoch start, must be no later than trusted receipt, and receipt must be no later than evaluation. The host fixture sets all times explicitly. Guest integration can supply same-boot QNX `CLOCK_MONOTONIC`. Receipt is diagnostic and never refreshes capture age. An age at the TTL is stale. Checked ordering precedes subtraction, and checked additions precede deadline construction. The latest and earliest capture may differ by at most the configured capture window. A previously eligible stream set past its capture TTL latches stale even if the next arriving set is fresh. [QNX monotonic clock](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.prog/topic/timing_Time_functions.html)

For each valid source use the engineering heuristic

```text
position_radius_m = k * position_sigma_m + max_speed_m_s * age_s
heading_radius_rad = k * heading_sigma_rad + max_turn_rad_s * age_s
```

Position sigma is an isotropic standard-deviation scale in meters, and heading sigma is a separate scale in radians. Reported scales and effective radii must each stay within their own configured ceiling. Calibration and a bounded movement model are assumed. A factor of three is an initial engineering choice and establishes no probabilistic coverage. Radii are evaluated at the snapshot timestamp. The resulting decision is usable only within its separately bounded lifetime.

[verifier.defaults.toml](../core/verifier.defaults.toml) is the CLI configuration, in a flat TOML subset with one `key = value` per line and an optional `#` comment. All keys are required exactly once. Durations in milliseconds convert to the API's integer nanoseconds. TTL is in (0, 1000] ms. The window and decision age must be positive and no greater than TTL. Recovery needs 2–1000 sets. The multiplier is 1–10. Position and heading sigma ceilings are positive and at most 1 m and 1 rad. Speed limits are positive and at most 10 m/s and 20 rad/s. Radius ceilings must cover the configured scaled sigmas, and position radius is capped at 1 m. Margins are nonnegative and below their respective radius ceilings. The maximum angular pair tolerance must be below pi. The reference-fit ceiling is positive and at most 1 m. The domain spans at most ±10,000 m per coordinate and an input heading magnitude between pi and 1,000,000 rad is configurable.

## Spatial decision

Compare all three pairs in WORLD. For each pair, position distance must be at most `radius_i + radius_j + position_margin_m`, and angular distance must independently pass its equivalent angular limit. Three passing edges qualify the set. Any failed edge yields ambiguity and HOLD. Even with one passing edge, the data can fit either a singleton fault or a shared fault in the agreeing pair. The verifier emits pair evidence without selecting a source. Missing, stale, malformed or invalid inputs block the set before pair comparison.

The replay fixture uses coordinates (1, 2) m for A and C and changes B to (1.2, 2) m with identity registration. At 10 ms capture age, the position radius is `3 * 0.005 + 0.2 * 0.010 = 0.017 m` for each source. The pair threshold is 0.039 m. The two B edges measure 0.2 m and the A–C edge measures 0 m. The decision is `HOLD_AMBIGUOUS/AMBIGUOUS`, with no specific source attribution. The replay then enrolls epoch 2 with a -0.2 m camera translation and qualifies two new three-source sets.

Two correlated faulty reporters can produce the same edge pattern as a single faulty reporter. The tests cover both patterns and confirm motion holds. A shared 5 m offset on all three channels produces agreement and can authorize simulated motion. That fault is unobservable from relative consistency alone. A shared calibration, shared upstream computation or clock fault can invalidate the independence assumption.

## State and authorization

```mermaid
stateDiagram-v2
    [*] --> INIT
    INIT --> VERIFIED: all sources qualify
    INIT --> HOLD: failed set
    VERIFIED --> HOLD: bad set or stale motion check
    HOLD --> REVALIDATING: begin with next epoch and new sessions
    REVALIDATING --> HOLD: failed set or expired evidence
    REVALIDATING --> VERIFIED: enough new sets and explicit finish
```

HOLD comprises `HOLD_FAULT`, `HOLD_STALE`, and `HOLD_AMBIGUOUS`. Valid observations alone cannot clear a latched hold. The trusted `fl_begin_revalidation` call requires the immediately next epoch and changed enrolled source and motion sessions. Sequence history and pending grants are cleared. Qualifying sets each advance all capture and sequence records. `fl_finish_revalidation` requires the configured count and a current latest set. Epoch wrap requires a new trusted authority instance and transport identity.

`fl_authorize` requires VERIFIED and still-current evidence. It checks version, epoch, motion session, increasing nonzero ID, creation and deadline, bounded duration, finite displacement and modeled speed limits. Proposal creation may be at the latest evaluation time or later. Expiry is the earliest of the proposal deadline, the evidence evaluation deadline and the oldest capture's TTL. The deadline is exclusive. The result echoes the exact proposal. `fl_consume` validates all fields and accepts the outstanding proposal once in the same verifier instance. A new evaluation, authorization attempt, or fault revokes the pending grant. A rejected command cannot move, and malformed commands alone do not change a still-current observation verdict. Native integration must preserve the single-use identity and enforce freshness and process-loss behavior where the motion executes.

## Replay format

`framelock_replay CONFIG SCENARIO` accepts the following whitespace-separated records. Names and field order are literal. Comments start with `#`. Integer times are ns, pose coordinates m, headings rad. Input is bounded to 512 bytes per line, fewer than 2,048 lines per file, and up to 256 decision events. An `evaluate` consumes its preceding batch of up to three `obs` records. A duplicate source or a missing record reaches the verifier and produces HOLD. Invalid text, field counts, numeric overflows or an invalid initial config exit 2 with stderr and zero decision rows. With a syntactically valid fixture, a verifier HOLD is a normal emitted result.

```text
init      now epoch motion_session session_A session_B session_C tx ty theta
begin     now epoch motion_session session_A session_B session_C tx ty theta
obs       version source frame valid has_fit epoch session seq capture receipt x y heading sigma_m sigma_rad fit_m
evaluate  now
finish    now
authorize now version epoch session id created expires duration dx dy dtheta
consume   now version epoch session id created expires duration dx dy dtheta
```

Source IDs 0, 1, 2 mean encoder, optical and reference. Frame IDs 1 and 2 mean WORLD and CAMERA. Init and begin construct version 1 registration records. JSONL version 1 contains action, verdict, authorization, stable reason, clock/epoch, exclusive validity deadline, recovery count and nullable hypothesis. `event` is the action field. `command` carries the request identifiers for motion events. `sources` reports per-source sequence, timestamps, age and computed radii. Unknown age is null and absent numeric metadata is zero. `pairs` includes evaluated edges only, with distances, tolerances and agreement flags. Identical fixtures and timestamps produce byte-identical output when repeated with the same build. Last-bit differences between math libraries are possible.

This software evaluates a virtual 2D model. It provides no clinical certification, physical robot validation, or demonstrated real-time bounds.

## Independent landmark ranges

When configured at initialization, the witness vetoes an otherwise consistent original observation batch. The verifier compares each measured range with the distance from the encoder-derived world translation to the corresponding surveyed landmark. The limit is the sum of the encoder position radius, the scaled range uncertainty, witness motion allowance, and the position margin. The witness gates translation only. Disagreement with the primary sources is ambiguous, and fresh witness evidence participates in explicit revalidation. See the [derivation and limits](PROMPT4_1_WITNESS_REPORT.md).
