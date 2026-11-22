# FRAMELOCK-X

A QNX 8.0 robotics research prototype for the QNX Global Hackathon 2026 Robotics & Medical category. FRAMELOCK-X connects spatial integrity checks to authoritative simulated motion transactions and explicit recovery. It uses three separate native QNX processes and an optional Windows workbench.

## Quick start

Use Python 3.11 or later. From a clone or extracted source release, start the workbench and open [localhost:8765](http://127.0.0.1:8765/).

```powershell
python dashboard/gateway.py
```

Replay opens a measured QNX recording even when the guest is offline. The [judge quick start](docs/QUICKSTART.md) covers the Windows C11 build, licensed QNX setup, deployment, live workbench, tests and experiment reproduction.

## Architecture

```mermaid
flowchart LR
  Browser["Spatial workspace"] -->|"localhost scenario requests"| Gateway["Windows Python gateway"]
  Gateway -->|"pinned SSH and SHA-256-verified deployment"| CLI["QNX command-line client"]
  subgraph VM["Isolated QNX 8.0 simulator"]
    CLI --> Sensor["Sensor simulator"]
    Sensor -->|"sample and registration"| Safety["Safety verifier and pose owner"]
    Sensor -->|"propose a step"| Motion["Motion client"]
    Motion -->|"exact transaction"| Safety
    Safety -->|"atomic publish"| Pose["Committed simulated pose"]
  end
```

- Three-source registration, age, uncertainty and pairwise spatial checks gate a step. Disagreement is reported as ambiguous when there is no basis for attributing it to one source.
- Safety owns the committed pose. Native IPC replies confirm completed steps. If a reply is lost, the client requires the authority's snapshot before it can reconcile the outcome.
- Recovery requires a new epoch and sessions, qualifying captures and explicit finish. The workbench presents committed, proposed and rejected poses, synchronized events, and comparison tables from frozen data.

The [architecture](docs/ARCHITECTURE.md), [IPC design](docs/IPC_DESIGN.md), and [portable algorithm](docs/ALGORITHM.md) describe the implementation and its assumptions.

## Evidence and limits

The current verifier rerun on the original frozen input set reported 1,016/1,056 correct classifications, 10/270 invalid commits and 337/786 valid commands held. Geometry B scored 1,039/1,056, 9/270 and 8/786 on those same inputs. Geometry B automatically resumes after its gate clears. FRAMELOCK-X requires explicit recovery, completing 3/3 recoveries with no premature resumes under the scripted policy. All methods missed the nine common-mode fault ticks.

Relative agreement cannot reveal a shared shift or establish which source failed. The VM tests cover simulated process failures, deadlines and recovery under observed scheduling. They do not establish physical hard real-time behavior, power-loss durability, physical-robot safety or medical certification.

- [Evidence index](docs/EVIDENCE_INDEX.md)
- [Final release audit](docs/FINAL_RELEASE_AUDIT.md)
- [Optional independent spatial witness and frozen comparison](docs/PROMPT4_1_WITNESS_REPORT.md)
- [Devpost description draft](docs/DEVPOST_DRAFT.md)
- [Three-minute demo storyboard](docs/DEMO_STORYBOARD.md)

Project source, documentation and included synthetic-simulator evidence are distributed under the [MIT License](LICENSE). Install the QNX SDK and obtain the guest system through the official QNX channels under the appropriate entitlement. The release package contains no QNX SDK or guest image.
