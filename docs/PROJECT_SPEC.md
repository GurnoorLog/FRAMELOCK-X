# FRAMELOCK-X project specification

FRAMELOCK-X is a QNX-native supervisor for a simulated planar robot. Before authorizing a proposed motion, it checks the consistency of independent spatial observations, their acquisition age and uncertainty, and the validity of the active registration and source sessions. It inhibits simulated motion and explains the decision when confidence is insufficient.

The project targets Robotics & Medical in the QNX Global Hackathon 2026, with a deadline of December 15 at 20:00 Europe/Rome per the project contract. The prototype demonstrates a spatial integrity failure a process heartbeat can miss, such as a shifted optical registration while its process continues delivering observations. The scope is a virtual robot with no connection to physical actuators, cameras, medical devices, or patients. It establishes neither medical certification nor a physical safety guarantee or real-time bound.

## Deterministic spatial model

The simulated end effector moves in a fixed two-dimensional base frame `WORLD`. Positions are in meters. Orientations are right-handed, counterclockwise radians, wrapped to `[-pi, pi)`. `T_parent_child` maps a child frame point into its parent, using `p_parent = R(theta) p_child + t`. Composition chains the right transform first. Camera frame `CAMERA` is mapped by `T_WORLD_CAMERA` for the current registration epoch. Reference markers are anchored in a separately modeled map tied to `WORLD` by an independent calibration.

| Source | Observation | Independence assumption |
|---|---|---|
| A, encoder | Kinematic end-effector pose in `WORLD` | No camera registration or landmark fit dependency |
| B, optical | Tracked end-effector pose in `CAMERA` | Separate acquisition noise, timing and fault path. Camera-to-world registration can drift |
| C, anchored reference | End-effector pose from a separately modeled sensor observing anchored landmarks, labeled `WORLD` | Separate noise, faults, calibration and marker geometry, without using A or B to fit its pose |

Generate independent deterministic random substreams from the scenario seed. All channels observe the same virtual state, while a separate scenario/evaluation path retains latent pose and fault labels. The verifier receives measurements and declared measurement quality only. A separately acquired reference fit may report its geometry residual and validity, including sufficient landmark geometry to observe heading. Occlusion and degenerate fits invalidate affected evidence.

A shared world offset, biased reference map, shared calibration, clock fault, correlated stream faults, or common software defect can make agreement misleading. Pairwise agreement is a consistency check. When two correlated faulty sources agree, the isolated source may be healthy. If all sources drift together within tolerances, no residual can reveal that drift. Three-way agreement supports authorization only under the declared independence, time and uncertainty assumptions.

## Candidate verification procedure

1. Validate message version, size, type, fields, source/frame binding, sender binding, finite values, uncertainty range and validity flags. Require active registration and enrolled source session. Use strictly increasing sequence per source session. Duplicate, out-of-order and wrapped sequences fail validation. Restart or exhaustion requires an explicit new session.
2. Use acquisition times from QNX `CLOCK_MONOTONIC` on the same boot. Check future timestamps before unsigned subtraction. Reject over-TTL captures even if delivery was immediate from the receiver's perspective. A host fixture injects a clock in its own domain. Arrival and wall-clock timestamps are diagnostic.
3. Transform eligible poses into `WORLD`. Compare all three pairs using Euclidean translation error and shortest angular distance, plus applicable reference-geometry tests. Invalid or overly uncertain sources block motion.
4. Illustrative position radius `r_i = k sigma_i + v_max age_i`. The angular counterpart uses `theta_sigma_i` and `omega_max`. Compare residuals to the sum of both radii and a configured base tolerance. This engineering heuristic assumes comparable isotropic reported deviations, bounded virtual speed, and registration errors represented by the model or the tolerance. It provides no statistical coverage guarantee. Enforce per-source effective radius ceilings so inflation cannot hide arbitrary discrepancy.
5. All three sources must agree before a command can be authorized. One agreeing pair whose members both disagree with the third may support a conditional outlier hypothesis if that pair is independent and usable. Partial, contradictory or unobservable failure patterns cannot establish isolation. Any detected outlier or ambiguity inhibits motion.
6. After a fault, explicitly request active revalidation. Establish a new registration epoch, re-enroll streams, flush old observations and pending authorizations, and require fresh, independent, qualifying captures under the new epoch before explicit completion. Revalidation acquires observations from the stationary virtual robot.

## Preliminary configuration

Prompt 1's portable thresholds are in [verifier.defaults.toml](../core/verifier.defaults.toml), with validation and added capture-window and recovery settings described in [ALGORITHM.md](ALGORITHM.md). The table also retains the proposed simulator and IPC settings for later phases. Thresholds require replay calibration on healthy and fault scenarios.

| Key | Initial value | Validation and rationale |
|---|---:|---|
| `sim_rate_hz` | 25 Hz | Positive integer within 20–50 Hz for the MVP. Nominal update period 40 ms |
| `capture_ttl_ms` | 150 ms | At least one nominal capture period, at most 1,000 ms for the MVP |
| `position_sigma_m` | 0.005 m | Simulation input scale, positive and at most `max_position_sigma_m` |
| `heading_sigma_rad` | 0.01 rad | Simulation input scale, positive and at most `max_heading_sigma_rad` |
| `max_position_sigma_m` | 0.015 m | Finite positive reported deviation ceiling |
| `max_heading_sigma_rad` | 0.03 rad | Finite positive reported deviation ceiling |
| `sigma_multiplier` | 3 | Finite, within [1, 10]. Fits synthetic noise scale |
| `max_speed_m_s` | 0.2 m/s | Finite positive, enforced by the virtual motion model |
| `max_turn_rad_s` | 0.5 rad/s | Finite positive, enforced by the virtual motion model |
| `position_margin_m` | 0.005 m | Finite nonnegative residual floor, smaller than `max_position_radius_m` |
| `heading_margin_rad` | 0.01 rad | Finite nonnegative residual floor, smaller than `max_heading_radius_rad` |
| `max_position_radius_m` | 0.075 m | Finite, at least `k * max_position_sigma_m` |
| `max_heading_radius_rad` | 0.165 rad | Finite, at least `k * max_heading_sigma_rad`. Pair thresholds must stay below pi |
| `max_reference_fit_residual_m` | 0.02 m | Finite positive limit on RMS landmark fit residual, separate from geometry degeneracy checks |
| `max_decision_age_ms` | 20 ms | Positive and at most one update period and the capture TTL |
| `ipc_timeout_ms` | 20 ms | Positive and at most one update period. Includes blocked send and reply |

Check all derived thresholds for finite arithmetic and representability in the timestamp units. The grant expiry is bounded by the earliest observation expiry, verifier decision age, and any shorter motion request lifetime. Re-evaluate sufficiency under measured scheduling jitter. Nominal cadence and deadlines are design inputs.

## Delivery phases

0. Windows audit, architecture, tested SE(2), QNX x86-64 cross-build and guest smoke test.
1. Portable validation, agreement, state machine, replay CLI and rigorous host tests.
2. Native QNX IPC and closed-loop motion verification in a guest.
3. Deterministic fault scenarios, two independent baseline implementations and evidence.
4. Readable host console with explicit live, replay and host-only connectivity modes.
5. Independent audit, evidence matrix and a short reproducible demo.
