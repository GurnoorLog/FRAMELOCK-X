# Prompt 3 recovery

**Status: PARTIAL.** Windows regressions and the frozen synthetic comparison passed reproducibility checks. A fresh deployment and execution on the retained QNX 8.0 guest requires an authenticated SSH session.

## What was recovered

Git reports an unborn `main` with an empty index. Both working-tree and staged diffs are empty because the project files are untracked. Prompt ownership was reconstructed from the documented checkpoints, file contents and saved evidence. File timestamps alone cannot establish exact changes.

The interrupted run left the scenario generator, both baseline implementations, a two-edge geometry ablation, the scoring runner, frozen inputs, a Windows test transcript, and a set of score artifacts whose hashes match the archived manifest. It also left QNX-only test instrumentation, cross-build and deployment support, a six-case guest race harness, and a completed native race run under `build/prompt3-race/before.txt`. That run exercised simulated service failure before a request, after receipt, while the reply was stalled, and after a grant, plus stale acquisition and malformed measurement handling.

This recovery added a score output-directory option and per-family detection reporting in `tools/run_experiments.py`, and added the native race transcript checker `tests/check_qnx_races.py`. It preserved the frozen corpus, prior evidence and verifier code.

## Tests and evidence

| Check | Result |
|---|---|
| Windows MinGW GCC, MSVC Release, and MSVC AddressSanitizer Release | 12/12 CTest entries per build, including the 66-case verifier suite |
| Frozen offline campaign | Two full runs validated the fixture hashes and regenerated the frozen inputs. Replay JSONL, results CSV and summary were byte-identical across runs |
| Native QNX x86-64 cross-build | Four ordinary IPC binaries built with strict C11 flags and passed ELF and loader checks |
| Recovered Prompt 2 QNX transcript | T1–T9 passed the existing checker. Two historical repeats matched 32 motion ticks and 70 safety decisions after normalization |
| Recovered Prompt 3 QNX transcript | All six cases passed pose and authorization checks. The post-grant case held at (0.004, 0.001, 0.002) through restart and reached (0.007997992001, 0.002007997995, 0.004) after explicit revalidation |
| Fresh native regression and race execution | Pinned loopback SSH reached guest authentication. Batch login had no accepted credential |

The ignored `build/prompt2-qnx/guest.txt` contains an earlier run that failed the process-name check. The final historical Prompt 2 transcript in `evidence/prompt2-qnx-ipc.txt` passed the checker. The two transcripts describe different runs.

## Frozen holdout results

Each arm used the same 44 families, seeds 731, 941 and 1301, and 1,056 scripted proposals. Calibration used seeds 17 and 31, with 32 valid proposals per arm. Detection accuracy counts direct diagnostic classifications. Motion errors count simulated commits and holds against the oracle.

| Arm | Detection accuracy | Fault episodes detected | Invalid commits | Valid commands blocked |
|---|---:|---:|---:|---:|
| Watchdog A | 981/1,056 | 78/105 | 75/270 | 0/786 |
| Geometry B | 1,039/1,056 | 102/105 | 9/270 | 8/786 |
| FRAMELOCK-X | 1,016/1,056 | 102/105 | 10/270 | 337/786 |
| Geometry B two-edge | 1,040/1,056 | 102/105 | 9/270 | 7/786 |

All arms passed the healthy stationary, moving and bounded-delay families without incorrect holds. FRAMELOCK-X detected all three drift episodes, with one invalid commit on the first hazardous tick. It made zero invalid commits in the missing, delayed-burst, service-unavailable, command-replay and expiry families. Every arm committed all nine common-mode hazard ticks. FRAMELOCK-X identified 37/39 identifiable source faults, issued 20 unsupported or incorrect specific hypotheses among 57, and reported ambiguity on 9/18 expected ambiguous ticks. The baselines do not emit attribution. FRAMELOCK-X completed 3/3 explicit recoveries with zero premature commits. All three baseline arms resumed prematurely in 3/3 because their gate clears automatically. These premature commits are scored separately from sensor and command validity.

The current runner schedules the registration 20 virtual milliseconds before evaluation. The archived results recorded `CAPTURE_ORDER` at the transition. The current runner qualifies the new epoch and completes recovery at the second qualifying set. The archived scores remain available as interrupted-run evidence.

The outputs give per-family detection and authorization counts in `build/prompt3-recovery/run-a/summary.md`, per-seed results in `results.csv`, and raw decisions in `replay-results.jsonl`. The campaign is open-loop with scripted truth and finite seeds. Persistent holds account for much of the valid-command cost. The TTL-fresh family still blocked 21/24 valid ticks in FRAMELOCK-X, as the previous observation set expired before the next evaluation and the hold latched. The historical post-grant challenge ended with expiry and did not establish that a delivered grant is rejected after verifier death while the grant remains live. The offline comparison exercised portable C replay on Windows. Native evidence exercised QNX IPC separately.

## Reproduction

```powershell
python -m tools.run_experiments --cli build/prompt1-gcc/framelock_replay.exe --compiler 'MinGW GCC 16.2.0' --output build/prompt3-recovery/run-a
python tests/check_qnx_e2e.py evidence/prompt2-qnx-ipc.txt --jsonl build/prompt3-recovery/prompt2-rechecked.jsonl
python tests/check_qnx_races.py build/prompt3-race/before.txt
```

After authenticating to the retained guest through the documented transport, deploy the ordinary build with `-Build prompt3-qnx` and run the Prompt 2 checker on its fresh transcript. Build and deploy the instrumented binaries with `tools/build-qnx-ipc.cmd <SDK> race` and `-Build prompt3-race`, then run the race checker on that separate transcript. Use distinct transcript paths to preserve the original runs.
