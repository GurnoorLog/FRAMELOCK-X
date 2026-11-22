# Engineering decisions

| Decision | Rationale and consequence |
|---|---|
| Original project source under MIT | Small permissive license for source, tests and docs. The external QNX SDK, guest images and platform redistribution remain governed by their own terms |
| Portable C11 with CMake and CTest | Minimal library with no third-party runtime dependencies. Windows MSVC and MinGW GCC can both build the tests |
| Explicit QNX Windows batch entry point | Calls the vendor initialization and tools within a single `cmd.exe` environment. Chooses the installed x86-64 target explicitly and checks the produced ELF |
| Checked, double-precision SE(2) | Finite inputs and representable results are required. Each function writes results only on success. Normalize angles before trig and heading addition |
| Use bounded problem-domain values in the future verifier | Finite doubles alone do not imply a plausible pose. Reduction of extreme headings is modulo the represented `2*pi` and cannot recover physical precision lost in the input. The base module rejects overflow in intermediate arithmetic |
| QNX OS authority and a stationary fail path | Verifier runs in the guest. Each simulated motion needs a bounded, proposal-specific grant. The dashboard may send scenario and revalidation requests |
| Separate modeled faults, clocks and truth | Pairwise isolation relies on declared source independence. Common guest timing and shared simulated state remain possible common-mode dependencies. Truth never reaches the gate |
| Conservative revalidation | A fault invalidates pending authorization. Recovery needs an explicit workflow with a new registration epoch and new qualifying observations |
| Generated Windows-compatible QNX target | QNX documents VirtualBox and VMware for Windows x86-64. VirtualBox is already installed on this host. Keep generated disks and credentials outside the project |
| Functional evidence first | Keep host tests, QNX artifact inspection and guest execution separate. Verify publication permissions before distributing QNX performance evaluations |

## Prompt 1

- The original build contract describes Linux/QEMU. The verified Windows host and existing VirtualBox guest take precedence for this phase. The QNX core self-test uses the same C sources as the host tests.
- Prompt 1's recovery sample count adds a guard to the master contract's explicit completion step. Both apply. A latch requires the next epoch, changed enrolled sessions, at least two new qualifying sets, and explicit completion with current evidence.
- The ambiguity requirement applies to observable disagreement patterns. With one agreeing edge the core reports a conditional outlier hypothesis and holds. With two correlated corrupt streams that agree, the hypothesis can point at the healthy stream. Three consistent but incorrect reports can qualify.
- Typed configuration and serialized calls keep the core independent of filesystem, clock, and IPC. The CLI requires the flat verifier configuration file. Simulator noise settings and IPC timeout remain in the project specification.
- The authorization API grants and consumes one exact proposal within the same serialized instance. Independent QNX-process enforcement and sender authentication remain responsibilities of the native service and motion integration.

## Prompt 2

- Native IPC uses explicit `ChannelCreate` plus `ConnectAttach` with private local endpoint discovery. Omitting `_NTO_CHF_UNBLOCK` keeps the kernel timeout effective for both SEND and REPLY states when a service stalls.
- Motion owns the only mutable pose; one synchronous sensor tick reads it, submits measurements, then triggers a fixed proposal. This ordering keeps captures and proposals inside the short decision window without changing the verifier.
- Safety binds sensor/control and motion requests to distinct kernel-reported PIDs. The epoch ledger reserves nonoverlapping blocks per instance within a private run directory. Restart deliberately requires revalidation. This demo trusts the launch environment and local UID.
- Timing, geometry and uncertainty are simulation conventions. Preserved core code and tests define the state machine. The native demonstration uses the corresponding checked, compiled defaults, manual scenario ticks for deterministic tests, and optional periodic operation.
