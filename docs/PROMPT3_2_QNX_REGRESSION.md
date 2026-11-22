# Prompt 3.2 native QNX regression

**Verdict: PARTIAL.** The fresh ordinary regression passed. The instrumented post-grant case committed a motion after the safety process exited while the delivered grant was still live.

## Fresh ordinary run

The retained guest identified itself as QNX 8.0.0 x86-64. The user installed their existing public key through a verified keyboard-interactive SSH session. The deployer used that key with strict host-key checking and the documented cipher and MAC. SSH and SCP succeeded. Fresh build outputs went to `build/prompt3_2/`, and each deployment used its own private guest directory.

The four ordinary IPC binaries, four instrumented IPC binaries, smoke binary and verifier runner cross-built using QNX SDP 8.0 GCC 12.2.0 for `gcc_ntox86_64`. All passed ELF64, x86-64 and QNX loader checks. Each of the three deployments matched all seven SHA-256 digests before execution, including the deployed shell harness. The host independently recomputed and checked the logged guest digests.

The smoke program exited 0, the portable verifier passed 66/66 cases on QNX, and the Windows-side checker passed T1–T9 on the fresh native transcript using the current ambiguity expectation. The two ordinary trials matched 32 logical motion ticks and 70 safety decisions after normalization. Both reached the final simulated pose `(0.023969560303, 0.006119888801, 0.012)` in meters and radians. The checker validated exact one-use command consumption, held-pose invariants, and recovery after a new epoch and explicit finish.

## Race run

| Case | Result | Observed outcome |
|---|---|---|
| Pre-request crash | PASS | Pose held. Transport returned ESRCH (3). |
| Crash after request receipt | PASS | Pose held. Transport returned ESRCH (3). |
| Stalled reply | PASS | Pose held. Transport returned ETIMEDOUT (260). |
| Post-grant crash | FAIL | Motion applied the already-delivered command after the verifier connection was observed dead. |
| Stale acquisition | PASS | Pose held and recovery was required. |
| Malformed float | PASS | Pose held and recovery was required. |

In the first post-grant run, the old safety process exited with status 137. The motion barrier observed the old connection dead with the grant deadline still open. Command 2 committed with about 15.198 ms remaining before expiry, advancing pose from `(0.004, 0.001, 0.002)` to `(0.007997992001, 0.002007997995, 0.004)`. The restarted service rejected the old command and held pose until explicit revalidation. A second fresh deployment reproduced the same 5/6 race result, with 15.176 ms remaining at the post-grant commit. The harness exited zero after collecting its observations. The outcome checker failed the post-grant invariant. The prior historical run reached expiry before commit, so the two observed schedules have different outcomes.

## Evidence and reproduction

Local evidence is under `build/prompt3_2/`. See `ordinary/guest.txt`, `ordinary/e2e.jsonl`, `ordinary/checker.txt`, `race/guest.txt`, `race/guest-repeat.txt`, the per-case race checker outputs, `windows-sha256.txt` and `source-sha256.txt`. This run added output-directory options to the three QNX build scripts and an optional SSH identity and artifact directory to the existing deployment script. It did not change verifier or simulator source.

```powershell
$base = 'build/prompt3_2'
$sdk = "$env:USERPROFILE/qnx800"
$key = "$env:USERPROFILE/.ssh/id_ed25519"
.\tools\build-qnx-ipc.cmd $sdk prompt3 "$base/ordinary"
.\tools\build-qnx-ipc.cmd $sdk race "$base/race"
.\tools\build-qnx-verifier.cmd $sdk "$base/ordinary"
.\tools\build-qnx.cmd $sdk "$base/ordinary"
Copy-Item "$base/ordinary/framelock_hello","$base/ordinary/verifier_tests" -Destination "$base/race"
.\tools\deploy-qnx-ipc.ps1 -Guest qnxuser@127.0.0.1 -Build prompt3-qnx -IdentityFile $key -ArtifactDirectory "$base/ordinary" -Transcript "$base/ordinary/recheck.txt"
.\tools\deploy-qnx-ipc.ps1 -Guest qnxuser@127.0.0.1 -Build prompt3-race -IdentityFile $key -ArtifactDirectory "$base/race" -Transcript "$base/race/recheck.txt"
python tests/check_qnx_e2e.py "$base/ordinary/recheck.txt"
python tests/check_qnx_races.py "$base/race/recheck.txt"
```
