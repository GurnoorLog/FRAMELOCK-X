# Judge quick start

Run commands from the repository root on Windows. Open the workbench with Python 3.11+ by running `python dashboard/gateway.py` and visiting [localhost:8765](http://127.0.0.1:8765/). Select **Replay** to inspect the bundled native capture. The archived experiment table also works offline. No npm install or signed-in service is required.

## 1. Build and test the portable verifier

Use CMake 3.20+, Python 3.11+, Ninja and MinGW GCC on PATH. A supported Visual Studio C++ installation can be used instead.

```powershell
cmake -S . -B build/judge/host -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Release
cmake --build build/judge/host
ctest --test-dir build/judge/host --output-on-failure
.\build\judge\host\framelock_replay.exe core/verifier.defaults.toml tests/fixtures/recovery.flx
```

With MSVC, use `cmake -S . -B build/judge/msvc -A x64`, build with `--config Release`, and run CTest with `-C Release`. The tested MSVC ASan setup additionally passes `-DFRAMELOCK_MSVC_ASAN=ON` in a separate build directory and puts the VS x64 ASan runtime on PATH.

## 2. Prepare QNX

Install the officially licensed Windows-host QNX SDP 8.0 tools, x86-64 target runtime and image builder. Use your own QNX 8.0 x86-64 VirtualBox guest with a documented loopback-only SSH port forward from `127.0.0.1:22280` to guest port 22. The tested user is the guest's `qnxuser` account. [Setup and VM notes](QNX_SETUP.md) · [Official QNX installation](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.qnxsdp.quickstart/topic/install_host.html)

Enable public-key login using your own key through the guest console or an already authenticated SSH session. Keep the private key on the host. Pin the guest key in `build/recovery/qnx-known-hosts`. On a fresh setup, obtain the offered public host key, compare its fingerprint to the guest's known host key through the VM console, and only then save the matching entry below. The example uses the tested Ed25519 key type.

```powershell
New-Item -Force -ItemType Directory build/recovery | Out-Null
ssh-keyscan -t ed25519 -p 22280 127.0.0.1 | Set-Content -Encoding ascii build/recovery/candidate-host-key
ssh-keygen -lf build/recovery/candidate-host-key
# Compare the fingerprint with the VM console before pinning.
Copy-Item build/recovery/candidate-host-key build/recovery/qnx-known-hosts
$key = "$env:USERPROFILE/.ssh/id_ed25519"
ssh -i $key -o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=yes -o UserKnownHostsFile=build/recovery/qnx-known-hosts -c aes128-ctr -o MACs=hmac-sha2-256 -p 22280 qnxuser@127.0.0.1 uname -a
```

Require a QNX 8.0.x x86-64 response before deployment.

## 3. Cross-build, deploy and check native execution

Run in PowerShell 7. Point `$sdk` to the directory containing `qnxsdp-env.bat`. Build scripts validate ELF64, x86-64 and the QNX loader. The deployment script verifies the guest identity and compares every artifact SHA-256 before running, in a new private guest directory each time.

```powershell
$sdk = "$env:USERPROFILE/qnx800"
$key = "$env:USERPROFILE/.ssh/id_ed25519"
$base = 'build/judge'
.\tools\build-qnx.cmd $sdk "$base/qnx"
.\tools\build-qnx-verifier.cmd $sdk "$base/qnx"
.\tools\build-qnx-ipc.cmd $sdk prompt3 "$base/qnx"
.\tools\build-qnx-ipc.cmd $sdk race "$base/race"
Copy-Item "$base/qnx/framelock_hello","$base/qnx/verifier_tests" "$base/race"
.\tools\deploy-qnx-ipc.ps1 -Guest qnxuser@127.0.0.1 -Build prompt3-qnx -IdentityFile $key -ArtifactDirectory "$base/qnx" -Transcript "$base/native.txt"
python tests/check_qnx_e2e.py "$base/native.txt" --jsonl "$base/native.jsonl"
foreach ($run in 'a','b') {
    .\tools\deploy-qnx-ipc.ps1 -Guest qnxuser@127.0.0.1 -Build prompt3-race -IdentityFile $key -ArtifactDirectory "$base/race" -Transcript "$base/race-$run.txt"
    python tests/check_qnx_races.py "$base/race-$run.txt"
}
```

Expect the guest smoke and verifier suite, ordinary T1–T9, and all seven race cases to pass. The native checker compares two seed-731 runs. A deadline-induced hold under VM load is a valid safety response. Preserve and report an attempt that fails its expected scenario criteria.

## 4. Attach the live workbench

```powershell
.\dashboard\build-guest.cmd $sdk "$base/workbench"
python dashboard/gateway.py --prepare "$base/workbench" --key $key
python dashboard/gateway.py --key $key
```

If the gateway is running already, stop that host process before starting it a second time. Select **Live**. Run Healthy step, Optical registration shift, Begin revalidation, Finish revalidation, then Healthy step. The browser requests a scenario and displays actual QNX results. [Workbench controls and tests](../dashboard/README.md)

## 5. Reproduce the comparison

```powershell
foreach ($run in 'a','b') {
    python -m tools.run_experiments --cli build/judge/host/framelock_replay.exe --compiler 'MinGW GCC' --output "build/judge/experiments-$run"
}
Get-FileHash build/judge/experiments-a/results.csv,build/judge/experiments-b/results.csv
```

Use matching toolchain builds when comparing binary hashes. Output repeatability applies to the generated CSV, JSONL and Markdown summary for the same binary and corpus. The manifest contains environment information. The current verifier reproduces a new evaluation on the frozen fixture set. Its outputs differ from the archived Prompt 3 scores because the runner's recovery timing and the verifier's attribution behavior were corrected. The original executable predates the repository's first checkpoint. The archived raw results remain available for inspection.
