# FRAMELOCK-X verification status

## Prompt 5

**READY for manual submission as a simulator prototype.** Fresh Windows, native QNX, race, live dashboard, and clean-source reproduction checks passed after removing CLI launch gaps from the native harness. Historical results and initial release-audit failures are preserved. [Final release audit](FINAL_RELEASE_AUDIT.md) · [Evidence index](EVIDENCE_INDEX.md)

## Prompt 4

**Prompt 4 is PASS for the local QNX workbench.** The loopback gateway reached the retained QNX 8.0 x86-64 guest over pinned SSH and verified 4/4 deployment hashes. A real 24-event QNX capture supplies Replay. Live Chrome interactions exercised healthy motion, optical fault, hold, revalidation, resumed motion and ambiguous disagreement. Displayed pose matched the authoritative status to the five decimal places shown. A separate native workbench test verified all six fault controls, disconnect and recovery of a committed command with a lost reply. The MinGW regression suite passed 12/12. Existing QNX and verifier sources and tests were preserved.

Browser screenshots and test logs are under `build/prompt4/`. The final layout was checked at 1440×900, 1920×1080 and 390×844. The [workbench guide](../dashboard/README.md) includes setup, test commands and a guided walkthrough.

## Prompt 3.3

**Prompt 3.3 is PASS for the tested QNX simulator.** Safety is the sole authoritative pose writer. Fresh native T1–T9, both seven-case race runs, the guest verifier and three Windows test configurations passed. [Transaction fix and evidence](PROMPT3_3_TRANSACTION_FIX.md)

## Prompt 3.2

**Prompt 3.2 is PARTIAL.** Fresh QNX smoke, portable verifier and ordinary IPC checks passed. The instrumented post-grant race reproduced a commit after safety exited while the delivered grant remained live. [Native regression report](PROMPT3_2_QNX_REGRESSION.md)

## Prompt 3.1

**Prompt 3.1 is PARTIAL.** The verifier now reports spatial ambiguity without an unsupported source diagnosis. Windows regressions and the independent holdout passed reproducibility checks. Fresh QNX execution requires a successful guest login. [Engineering report](PROMPT3_1_ENGINEERING_REPORT.md)

## Prompt 3 recovery

**Prompt 3 is PARTIAL.** The frozen comparison reproduced across two offline runs, Windows regressions passed, and recovered QNX race evidence passed six outcome checks. Fresh guest execution awaits SSH authentication. [Recovery report](PROMPT3_RECOVERY.md)

## Prompt 2 verification

**Prompt 2 is PASS on November 22, 2026.** Three independently launched QNX 8.0.0 x86-64 processes exercised the real native channels. Repeat A used sensor PID 9109530, motion PID 9121819 and safety PID 9134108. The restarted safety PID was 10182684. Repeat B used 10547226, 10559515 and 10571804, then restarted safety as 11620380. QNX `pidin` executable names, direct native status replies and kernel-reported sender PIDs agree with the launch records. [Guest transcript](../evidence/prompt2-qnx-ipc.txt), [raw decision and pose events](../evidence/prompt2-e2e.jsonl)

All four programs passed strict C11 cross-compilation with QNX SDP 8.0 GCC 12.2.0, variant `gcc_ntox86_64`. The SDK verified ELF64, x86-64 and interpreter `/usr/lib/ldqnx-64.so.2` for each executable. SCP and guest SHA-256 checks succeeded. The guest reran the preserved Prompt 0 smoke program and all 66 Prompt 1 verifier cases with exit 0. Windows MinGW GCC, MSVC and MSVC AddressSanitizer each passed the prior 12 CTest entries again. The scripts and exact commands are in [QNX setup](QNX_SETUP.md#reproduce-the-native-ipc-tests) and the [Windows regression output](../evidence/prompt2-windows.txt).

Observed repeat-A poses below are `(x_m, y_m, heading_rad)`. Repeat B matched all 32 motion ticks and 70 safety decisions after normalizing run-specific identifiers. Each run applied six uniquely matched authorizations and held on the other 26 attempts.

| Test | Result | Numeric and native evidence |
|---|---|---|
| T1 | PASS | `(0, 0, 0)` → `(0.007997992001, 0.002007997995, 0.004)` after two consumed commands |
| T2 | PASS | Both poses `(0.007997992001, 0.002007997995, 0.004)`. First optical disagreement measured 0.198082177 m against 0.035034422 m |
| T3 | PASS | `(0.007997992001, 0.002007997995, 0.004)` → `(0.011993960012, 0.003023989952, 0.006)` only after a new epoch, qualifying sets, explicit finish and a new command. The previous exact command was rejected |
| T4 | PASS | Both poses `(0.011993960012, 0.003023989952, 0.006)` during ambiguity and missing-reference checks |
| T5 | PASS | Both poses `(0.019979760134, 0.005079939467, 0.010)`. Native requests failed with QNX ETIMEDOUT (260) when paused and ESRCH (3) after SIGKILL |
| T6 | PASS | Both poses `(0, 0, 0)`. Short, wrong-version and wrong-length packets returned EPROTO. A CLI step around the sensor returned EPERM |
| T7 | PASS | Both poses `(0.015987888048, 0.004047971808, 0.008)` after the initial valid step in the duplicate probe. Duplicate, expired and stale checks each denied movement |
| T8 | PASS | `(0.019979760134, 0.005079939467, 0.010)` remained fixed across restart, old command and fresh startup samples, then moved to `(0.023969560303, 0.006119888801, 0.012)` after explicit revalidation |
| T9 | PASS | Both independent seed-731 runs reached `(0.023969560303, 0.006119888801, 0.012)` with identical normalized decisions and motions |

Two strict build issues were fixed before deployment. The initial harness exited before service startup due to a checksum-loop typo. The first complete guest run failed recovery because separate CLI invocations exceeded the verifier's 20 ms decision lifetime. It held pose. Explicit completion now refreshes the observations within the same native sensor request after the qualifying count is met, preserving the original deadline and verifier. The failed trace excerpt and final raw output are in the guest transcript.

Known limits include PID and launch-directory trust, QNX x86-64 wire compatibility, compiled native verifier defaults, and VM scheduling. The motion process brackets the tentative pose write with expiry checks and rolls back before replying if the second check fails. Reply delivery and pose commit are separate operations. A valid reply already delivered before a crash can still be applied inside its expiry. T5 exercised a stall before receipt and a dead channel. Post-receive stalling remains an untested fault case. Correlated faults can still mislead diagnosis, and a common-mode shift can remain invisible. The temporal uncertainty rule is a heuristic. [Native design](IPC_DESIGN.md), [portable algorithm](ALGORITHM.md)

Prompt 3 can proceed from this evidence. The retained VM remains running; the harness stopped its own test processes.

## Prompt 1 verification

**Prompt 1 is PASS on November 22, 2026.** The C11 verifier, exact-command grant/redeem API, versioned JSONL replay, and regression suite passed the portable phase gate. The retained QNX guest independently ran the core test executable.

| Environment | Observed result |
|---|---|
| Windows MinGW GCC 16.2.0 / Ninja 1.13.2 | Clean Release build, 12/12 CTest and 66/66 named verifier cases. [Transcript](../evidence/prompt1-gcc.txt) |
| Windows MSVC 19.50.35721.0 / VS Build Tools 2026 | Clean x64 Release build, 12/12 CTest and 66/66 named verifier cases. [Transcript](../evidence/prompt1-msvc.txt) |
| Windows MSVC AddressSanitizer | Clean x64 Release build, 12/12 CTest and 66/66 named verifier cases. Both the CLI and core test executable import the ASan runtime. [Transcript](../evidence/prompt1-asan.txt) |
| QNX SDP 8.0, GCC 12.2.0 target `gcc_ntox86_64` | Strict C11 cross-build exited 0. SDK readelf verified ELF64, x86-64 and the QNX loader |
| QNX 8.0.0 x86-64 on retained VirtualBox 7.2.22 | SCP exit 0 and matching SHA-256. Guest ran 66/66 core cases, stderr 0 bytes, guest exit 0, SSH exit 0. [Cross-build and guest transcript](../evidence/prompt1-qnx.txt) |

The 12 CTest entries on each host include the original nine SE(2) tests, the 66-case verifier runner, and two replay integration entries. Initial MSVC attempts caught a signedness warning (C4389) and a non-lvalue array warning (C4223). Both portability issues were corrected before the clean reruns. MinGW sanitizer libraries were previously found unavailable. The supported local sanitizer run used MSVC ASan.

Exact configure, clean build and test commands were run with CMake 4.2.3. The MinGW tools and the x64 MSVC ASan DLL directory were on PATH where required.

```powershell
cmake -S . -B build/prompt1-gcc -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Release
cmake --build build/prompt1-gcc --clean-first
ctest --test-dir build/prompt1-gcc --output-on-failure
cmake -S . -B build/prompt1-msvc -G 'Visual Studio 18 2026' -A x64
cmake --build build/prompt1-msvc --clean-first --config Release
ctest --test-dir build/prompt1-msvc -C Release --output-on-failure
cmake -S . -B build/prompt1-asan -G 'Visual Studio 18 2026' -A x64 -DFRAMELOCK_MSVC_ASAN=ON
cmake --build build/prompt1-asan --clean-first --config Release
ctest --test-dir build/prompt1-asan -C Release --output-on-failure
.\tools\build-qnx-verifier.cmd "$env:USERPROFILE\qnx800"
.\build\prompt1-gcc\framelock_replay.exe core/verifier.defaults.toml tests/fixtures/recovery.flx
```

The [Windows replay transcript](../evidence/prompt1-replay.jsonl) records an exact grant, a 0.2 m optical outlier against a 0.039 m tolerance, HOLD while two new sets qualify in epoch 2, recovery after explicit completion, and ambiguity with three disagreeing sources. The adversarial core cases show both false isolation under two correlated faulty channels and authorization under a shared offset. These are limitations of the measurements available to the verifier. [Algorithm and limitations](ALGORITHM.md)

The Prompt 1 checkpoint provided the portable API used by the native integration.

## Prompt 0 verification history

**Prompt 0 is PASS.** On November 22, 2026, Prompt 0.1 booted the retained VirtualBox guest, verified QNX 8.0.0 x86-64, and ran the cross-built FRAMELOCK-X smoke program there. All nine tests passed again on each existing Windows test build. [Guest recovery transcript](../evidence/qnx-guest-attempt.txt)

## Prompt 0.1 recovery

| Check | Observed |
|---|---|
| Hypervisor | VirtualBox `7.2.22r175245`, Windows Hypervisor Platform/NEM, host Intel Core i7-14700HX. No host security or firmware settings were changed |
| CPU features | Compared with 7.1.10, guest XSAVE, AVX, and AVX2 changed from 0 to 1 in the startup CPUID log. OSXSAVE was still 0 in that startup snapshot. The guest and host XSAVE areas both reported `0x340/0x340` |
| Boot | At the first capture, about eight seconds after start, QNX had advanced past the boot loader to service initialization. The later console showed `Startup complete` and the QNX version banner |
| Guest identity | `uname -a` returned `QNX framelock-qnx8 8.0.0 2026/10/30-09:10:05EDT x86pc x86_64`. `uname -m` returned the machine identifier `x86pc` |
| Network and transfer | Guest `vtnet0` was UP and RUNNING at `10.0.2.15`. SCP over host loopback `127.0.0.1:22280` transferred 9,240 bytes and returned 0. Guest SHA-256 matched the host ELF, `da8ff0b8fd0a751dc63c84479a98ca22081276853369428ea07fe9cc1c284e80` |
| Real guest execution | Stdout was `FRAMELOCK-X: QNX Neutrino x86-64 smoke test`. Stderr was 0 bytes. Guest and SSH exits were both 0 |
| Regression checks | Existing MinGW Release, MSVC Release, and MSVC AddressSanitizer Release suites each returned 9/9. The rerun of `tools\build-qnx.cmd` exited 0 and produced the same SHA-256 and QNX ELF metadata |

Default SSH negotiation reported `Corrupted MAC on input`. The guest offered AES-CTR ciphers and public-key or keyboard-interactive authentication. Setting `aes128-ctr`, `hmac-sha2-256`, and keyboard-interactive authentication for this guest resolved the connection. The previous 7.1.10 Extension Pack still reports a version mismatch under the 7.2.22 host installation. It was unused by this test and did not block boot or SCP. [Reproduction commands](QNX_SETUP.md#transfer-and-run), [Oracle changelog](https://docs.oracle.com/en/virtualization/virtualbox/7.2/relnotes/ChangeLog.html)

The VM remains running on its retained disk and settings. Its pre-boot configuration and logs were archived under `build/recovery/prior-20261122-011313/`. Console captures and the regression command output are under `build/recovery/`. VM files remain in their original locations outside the repository.

## Windows audit

| Item | Observed |
|---|---|
| OS | Windows 11 Home, x64, version 26H2, build 26300.9711. The NT compatibility registry reports `Windows 10 Home` under `ProductName`, with edition `Core`; `cmd /c ver` reports `10.0.26300.9711` |
| Disk | C: 101,845,409,792 bytes free (94.85 GiB). D: 4,992,561,152 bytes free (4.65 GiB) at audit |
| RAM | `GlobalMemoryStatusEx` reported 16,895,053,824 usable physical bytes (15.73 GiB), with 2,991,480,832 bytes available at sampling. CIM access and the installed-memory API could not supply a DIMM total in the sandbox |
| Shells | PowerShell 7.6.9, Windows PowerShell 5.1.26100.9711, Command Prompt 10.0.26300.9711 |
| Version control | Git 2.52.0.windows.1. `git init -b main` initialized this repository |
| Host C/C++ | MSVC 19.50.35721.0 through Visual Studio Build Tools 2026 18.1.1, MSBuild 18.0.5+e22287bf1, Windows SDK 10.0.26100.0. MinGW-w64 GCC/G++ 16.2.0 under `C:\msys64\mingw64\bin`. No standalone Clang detected on PATH |
| Build and dev tools | CMake 4.2.3, Ninja 1.13.2, MinGW Make 4.4.1, Python 3.13.4 x64 plus `py`, OpenSSH for Windows 9.5p2 with `scp`. Node, Java, Go and .NET were also discoverable |
| Virtualization | VirtualBox 7.1.10r169112 during the initial audit and 7.2.22r175245 at recovery. A host-only interface and enabled DHCP server were listed during the initial audit. VBox startup logs show use of Windows Hypervisor Platform/NEM. VMware and QEMU were not found in PATH or the originally inspected installation locations. A WSL launcher is present |
| QNX guest media | Before generation, VirtualBox listed only a Kali Linux VM, no running guests and no registered QNX disk. No QNX Quick Start QEMU package was found in installed SDP metadata. The SDK generated a QNX x86-64 disk during this task |

The audit used Windows version registry fields, `Get-PSDrive`, Python's call to `GlobalMemoryStatusEx`, `Get-Command`, installed application registry entries, `vswhere`, tool version commands, and `VBoxManage list vms`, `list runningvms`, `list hostonlyifs`, `list dhcpservers` and `list hdds`. The VirtualBox inventory reported `E_ACCESSDENIED (0x80070005)` inside the sandbox and succeeded outside it.

## QNX installation and artifact

Software Center 2.0.4 was detected under `C:\QNX\QNX Software Center` from installed feature metadata. The configured SDK is the existing `%USERPROFILE%\qnx800` tree. The package IDs below describe the observed installation. QNX has published 8.0.6 release notes. The locally installed package set was used for the build, and package availability under the account entitlement was not checked. [QNX SDP 8.0.6 release notes](https://qnx.com/developers/docs/relnotes8.0/com.qnx.doc.release_notes/topic/8.0.6_prod_release_notes/8.0.6_rn.html)

| Component | Observed |
|---|---|
| Base `com.qnx.qnx800` | `8.0.0.00141T202311271501L` |
| Windows x64 GCC tools | `12.2.0.01008T202610011452L` |
| Windows x64 binutils | `2.43.0.00101T202411221147L` |
| Host `mkqnximage` | `0.6.0.06031T202610011839L` |
| QNX target startup package | `0.2.0.00206T202610012317L` |
| Target OpenSSH package | `0.5.1.00009T202608101640L` |
| `QNX_HOST` | `%USERPROFILE%\qnx800\host\win64\x86_64` |
| `QNX_TARGET` | `%USERPROFILE%\qnx800\target\qnx` |
| Compiler and configuration | `%QNX_HOST%\usr\bin\qcc.exe`, `%QNX_HOST%\etc\qcc\gcc\12.2.0\gcc_ntox86_64.conf`. `qcc -V` listed `12.2.0,gcc_ntox86_64` as default |
| x86-64 runtime and tools | Target x86-64 `bin/boot/lib/sbin/usr`, `/usr/lib/ldqnx-64.so.2` and SDK `ntox86_64-readelf.exe` present |

The vendor `qnxsdp-env.bat` ran in the same command process as `qcc`. The successful build is recorded in [qnx-cross-build.txt](../evidence/qnx-cross-build.txt) with actual commands, full ELF inspection and SHA-256. The relevant markers are `ELF64`, `Advanced Micro Devices X86-64` and interpreter `/usr/lib/ldqnx-64.so.2`. The artifact also depends on `libc.so.6` and `libgcc_s.so.1`.

## Host results

| Build | Result |
|---|---|
| MinGW GCC, Release, strict C11 | 9 passed, 0 failed |
| MSVC, Release, strict C11 | 9 passed, 0 failed |
| MSVC AddressSanitizer, Release | 9 passed, 0 failed after correcting C5072 by enabling debug symbols |
| MinGW combined ASan/UBSan | Link failed with `cannot find -lasan` and `cannot find -lubsan`; no MinGW sanitizer run |
| Windows GCC compiling `qnx/hello.c` | Expected exit 1 from the QNX compile-time guard |
| GitHub Actions | Workflow added for Windows MSVC and Ubuntu GCC ASan/UBSan. CI execution has not been observed |

Exact CMake, CTest and guard commands and passing case names are in [windows-host-tests.txt](../evidence/windows-host-tests.txt). The failed MinGW sanitizer attempt was configured using `cmake -S . -B build/host-gcc-san -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Debug -DFRAMELOCK_SANITIZERS=ON` and built with `cmake --build build/host-gcc-san`. The first MSVC ASan build failed with C2220/C5072 because Release omitted debug info. Rebuilding with the corrected `/Z7` setting passed.

## Initial VirtualBox failure and recovery history

`mkqnximage` generated the disk and registered `framelock-qnx8`, but VBox reported `VERR_PATH_NOT_FOUND` attaching the generated disk. Converting the raw disk and attaching the VDI from the standard VirtualBox VM folder resolved the storage error. The host-only adapter then failed at power-on with `VERR_INTNET_FLT_IF_NOT_FOUND`. Per-VM NAT with loopback SSH forwarding resolved that startup error. The log records Windows Hypervisor Platform/NEM and guest XSAVE and AVX disabled despite their presence on the host. The exact failure cause remains unconfirmed, but the observations are consistent with the CPU-feature limitation addressed by newer VirtualBox releases. [QNX guest attempt evidence](../evidence/qnx-guest-attempt.txt), [VirtualBox 7.1.12 changelog](https://download.virtualbox.org/virtualbox/7.1.12/UserManual.pdf), [VirtualBox 7.2 changelog](https://download.virtualbox.org/virtualbox/7.2.0/UserManual.pdf)

The initial attempt ended with the guest powered off and retained. The user subsequently updated VirtualBox. Prompt 0.1 reused the same VM configuration under `%LOCALAPPDATA%\FRAMELOCK-X\qnx8-vbox` and its attached disk under `%USERPROFILE%\VirtualBox VMs`. The guest booted with the new VirtualBox version and passed the smoke check above.

Prompt 0 implemented SE(2), the QNX smoke program, build tooling, tests and design documentation.

## Optional witness feature branch

The Prompt 4.1 branch evaluates an optional translation witness against the original three-source release and Geometry B with identical witness inputs. The frozen results expose higher hold costs and missed correlated translation and heading faults. Keep `07fd70d` as the release checkpoint. See the [witness report](PROMPT4_1_WITNESS_REPORT.md).
