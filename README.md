# FRAMELOCK-X

**Active Spatial Integrity Verification on QNX**

FRAMELOCK-X is a QNX-native software safety prototype that verifies spatial consistency before authorizing simulated robot motion. Sensors can report timely, well-formed observations that disagree about where the robot is. The verifier evaluates that disagreement at the point where a simulated step would be committed.

![Rerun showing the recorded optical registration fault](docs/images/public-rerun-fault.png)

The recorded QNX 8.0 replay opens at the optical registration fault. Encoder–optical disagreement reached **202.5 mm** against a **35.1 mm** limit. QNX raised an ambiguous HOLD and rejected the proposal without advancing the authoritative pose. [Publication status and replay setup](docs/PUBLIC_RELEASE_AND_VERCEL.md)

## Core, CLI, and Studio

- **FRAMELOCK-X Core** is the QNX-native spatial verification middleware. It owns simulated motion decisions and the authoritative committed pose.
- **FRAMELOCK-X CLI** provides read-only native diagnostics, offline verification with the original C11 verifier, and machine-readable reports. See the [CLI guide](CLI/README.md) and [validation report](CLI/VALIDATION.md).
- **FRAMELOCK-X Studio** is the interactive, read-only browser replay. [Open Studio](https://framelock-x.vercel.app/demo/).

### CLI quick start

From the repository root with CMake, Ninja, a C11 compiler, and Python for tests:

```powershell
cmake -S CLI -B build/cli -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/cli
ctest --test-dir build/cli --output-on-failure --no-tests=error
.\build\cli\framelock.exe inspect --file dashboard/demo.jsonl --event 6
.\build\cli\framelock.exe inspect --file dashboard/demo.jsonl --event 6 --json
.\build\cli\framelock.exe verify --file tests/fixtures/recovery.flx --json
```

The Windows suite passed all 22 methods. On an isolated QNX 8.0 x86-64 VM, native status and pose inspection matched the existing client, including the reported pose and last committed transaction identifiers. Both returned exit 4 when their services were stopped. This run covered the startup pose and service loss. Offline verification reports its own simulated verdict and always marks motion authorization false.

## Quick start

Build the static, read-only replay with Node 22.12 or later.

```powershell
npm --prefix dashboard/viewer ci
npm --prefix dashboard/viewer run build:public
python -m http.server 8766 --directory build/public-replay
```

For the local Live and Replay workbench, install the pinned Python dependencies and build its separate viewer entry. Use Python 3.11 or later.

```powershell
python -m pip install -r dashboard/viewer/requirements.txt
npm --prefix dashboard/viewer run build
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

The optional independent witness compares simulated ranges to three surveyed landmarks. The recorded witness demonstration includes disagreement, two qualifying sets, explicit finish, and a separate commit. Its translation coverage depends on geometry, and heading and correlated faults remain limitations.

## Evidence and limits

The current verifier rerun on the original frozen input set reported 1,016/1,056 correct classifications, 10/270 invalid commits and 337/786 valid commands held. Geometry B scored 1,039/1,056, 9/270 and 8/786 on those same inputs. Geometry B automatically resumes after its gate clears. FRAMELOCK-X requires explicit recovery, completing 3/3 recoveries with no premature resumes under the scripted policy. All methods missed the nine common-mode fault ticks.

Relative agreement cannot reveal a shared shift or establish which source failed. The VM tests cover simulated process failures, deadlines and recovery under observed scheduling. They do not establish physical hard real-time behavior, power-loss durability, physical-robot safety or medical certification.

- [Evidence index](docs/EVIDENCE_INDEX.md)
- [Final release audit](docs/FINAL_RELEASE_AUDIT.md)
- [Optional independent spatial witness and frozen comparison](docs/PROMPT4_1_WITNESS_REPORT.md)
- [Devpost description draft](docs/DEVPOST_DRAFT.md)
- [Three-minute demo storyboard](docs/DEMO_STORYBOARD.md)

Project source, documentation and included synthetic-simulator evidence are distributed under the [MIT License](LICENSE). Install the QNX SDK and obtain the guest system through the official QNX channels under the appropriate entitlement. The release package contains no QNX SDK or guest image.
