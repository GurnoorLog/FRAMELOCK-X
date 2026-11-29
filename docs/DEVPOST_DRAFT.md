# FRAMELOCK-X · Devpost draft

**Category** Robotics & Medical
**Tagline** Spatial integrity verification and authoritative simulated motion on QNX 8.0.

## Inspiration

A robot can receive timely, well-formed measurements from sensors that disagree about where it is. We wanted to show how that disagreement can be made visible and acted on at the point where simulated movement is committed.

## What it does

FRAMELOCK-X compares three pose observations in a common reference frame. It checks source identity, registration epoch, capture age, and uncertainty. When observations disagree or freshness expires, the safety service holds movement. Restart and fault recovery use a new registration epoch and require explicit revalidation.

The full-screen Rerun 0.44.0 workbench displays confirmed QNX pose history, proposed and rejected steps, residuals, and the native event timeline. The saved Replay opens at an optical registration fault where the encoder and optical estimates were 202.51 mm apart against a 35.15 mm limit. QNX held the last committed pose. Live uses the same views and a separate control dialog.

## How we built it

We wrote a portable C11 verifier and connected it to three QNX Neutrino processes through native message passing. QNX safety is the sole owner of the authoritative simulated pose. It validates and commits the exact transaction before replying. If the reply is lost, a subsequent authoritative read resolves whether the pose was committed. The localhost workbench runs on Windows and connects to an isolated guest over pinned SSH.

## What we learned

On a fresh rerun using the frozen inputs, the fixed-threshold Geometry B baseline classified 1,039 of 1,056 ticks correctly. FRAMELOCK-X classified 1,016 and blocked 337 of 786 oracle-valid commands under its conservative policy. FRAMELOCK-X completed all three explicit recoveries with no premature resumes. Every method missed shared common-mode offsets. The verifier reports ambiguity when the available measurements cannot identify a unique cause.

A recurring process-exit race led to the most important architectural change. Moving the authoritative commit into safety removed the client-side write after safety exit. The transaction tests distinguish an already committed command with a lost reply from one that never committed.

An optional experimental witness compares independently simulated ranges to three surveyed landmarks. The live witness demonstration shows disagreement, two fresh qualifying evidence sets, explicit finish, and a separate accepted proposal. Range geometry constrains translation in the tested setup. Heading, correlated witness faults, and the trade-off between extra holds and coverage remain limitations. Standard three-source replay and the frozen comparison remain available.

## Scope

This is a simulated robotics research prototype. We measured process-crash recovery in QNX 8.0. Physical hard real-time guarantees, power-loss durability and medical certification are outside the evidence.

**Built with** C11, QNX SDP 8.0, QNX Neutrino IPC, Python, and the open-source Rerun 0.44.0 WebViewer and SDK.
**License** MIT for the project files. QNX SDK and guest media are obtained separately.
