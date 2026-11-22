# FRAMELOCK-X

FRAMELOCK-X checks independent spatial measurements, registration, capture freshness and uncertainty before a QNX process authorizes a **simulated** robot motion. The prototype is for the QNX Global Hackathon Robotics & Medical category. It has no physical robot or medical use.

The repository includes the checked C11 SE(2) library, portable three-source verifier, deterministic replay CLI, and native QNX safety, sensor and motion processes. See the [verification status](docs/STATUS.md) for the checks run on Windows and QNX.

## Run the native QNX demonstration

With the installed QNX SDP and the reachable QNX 8.0 x86-64 VM, build the native services and run the two-repeat guest fixture. The [setup guide](docs/QNX_SETUP.md#reproduce-the-native-ipc-tests) gives the exact PowerShell commands and SSH prerequisites. The fixture demonstrates motion, optical fault inhibition, explicit recovery, native protocol rejection, and safety process failure. The [numerical checker](tests/check_qnx_e2e.py) uses the recorded guest decisions and pose updates.

## Windows host tests

Use CMake 3.20+ and Visual Studio with the C++ desktop build tools and Windows SDK installed. Run these commands from the repository root in PowerShell.

```powershell
cmake -S . -B build/host -A x64
cmake --build build/host --config Release
ctest --test-dir build/host -C Release --output-on-failure
```

With MinGW GCC and Ninja on PATH, use a separate build directory.

```powershell
cmake -S . -B build/host-gcc -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Release
cmake --build build/host-gcc
ctest --test-dir build/host-gcc --output-on-failure
```

For MSVC AddressSanitizer, use an x64 Developer PowerShell with the MSVC ASan component installed and its runtime DLLs discoverable on PATH. Use `-DFRAMELOCK_MSVC_ASAN=ON` in a separate build directory and build the Release configuration. For GCC/Clang with both sanitizer runtimes available, `-DFRAMELOCK_SANITIZERS=ON` enables ASan and UBSan.

## Replay a portable fixture

From PowerShell after the MSVC build, run the recorded agreement, optical shift, recovery and ambiguity sequence.

```powershell
.\build\host\Release\framelock_replay.exe core/verifier.defaults.toml tests/fixtures/recovery.flx
```

For the Ninja build use `build\host-gcc\framelock_replay.exe`. The versioned JSON Lines contain source ages, residuals, hypotheses, state, and per-command authorization. See the [algorithm and formats](docs/ALGORITHM.md).

## QNX smoke test

Provide your actual QNX SDP 8.0 installation directory. The example below uses the profile-relative path found on the development host.

```powershell
.\tools\build-qnx.cmd "$env:USERPROFILE\qnx800"
```

The script calls `qnxsdp-env.bat`, selects `gcc_ntox86_64`, and verifies the emitted ELF with the SDK's `ntox86_64-readelf`. A successful build produces `build/qnx/framelock_hello`. The [QNX setup guide](docs/QNX_SETUP.md) covers the Windows VirtualBox target and guest execution.

To build the verifier self-test with the same QNX toolchain, run `.\tools\build-qnx-verifier.cmd "$env:USERPROFILE\qnx800"`. It writes `build/prompt1-qnx/verifier_tests`. Use the verified [QNX transfer procedure](docs/QNX_SETUP.md#transfer-and-run) with that executable. The [guest test transcript](evidence/prompt1-qnx.txt) records the executed case names and exit status.

## Design

- [Project specification](docs/PROJECT_SPEC.md) covers measurement models, observability and candidate thresholds.
- [Architecture](docs/ARCHITECTURE.md) defines message semantics, native IPC and motion authorization.
- [Test plan](docs/TEST_PLAN.md) defines test expectations and experimental baselines.
- [Engineering decisions](docs/DECISIONS.md) records tools, assumptions and tradeoffs.

FRAMELOCK-X source, tests and documentation use the [MIT license](LICENSE).
