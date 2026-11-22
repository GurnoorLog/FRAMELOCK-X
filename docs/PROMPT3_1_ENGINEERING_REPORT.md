# FRAMELOCK-X Prompt 3.1 engineering report

**Verdict: PARTIAL.** The attribution correction passed portable validation and the independent seeded replay. Fresh native QNX execution remains blocked by guest authentication.

## Evidence and evaluation setup

The repository has an unborn `main` and an empty index. Before editing, the audit captured Git status, source hashes, the GCC CMake cache, verifier defaults and the actual original Windows replay binary in `build/prompt3_1/before/`. Its SHA-256 matches the Prompt 3 replay manifest. All 20 historical evidence files still match their before-edit hashes.

Development used seeds 211 and 419. The final holdout used seeds 1571, 1879 and 2081 over all 44 existing fault families. Before scoring, the runner recorded the generated fixtures, both binary hashes, configuration, generator and scorer hashes in the holdout freeze manifest. Each arm received identical inputs. The frozen historical campaign was also rerun with both binaries. No tolerance, deadline, eligibility requirement or recovery policy was adjusted against the holdout. A second full holdout run reproduced the fixture, tick and score hashes. Each C replay was also checked for byte-identical output on a second invocation.

## Historical audit of 337 valid-command holds

The original 337/786 rate is an oracle-valid hold rate. The scripted oracle marks the command against the scenario hazard schedule. It does not certify every pose as safe in the physical world or account for the verifier's need to re-establish authority. The audit retains that denominator and labels each held tick by immediate cause.

| Immediate cause | Count | Evidence |
|---|---:|---|
| Direct spatial false positive | 6 | All six were in optical near-threshold episodes. Source-quality checks passed and at least one pair failed. |
| Prior batch expired | 9 | The new sources passed quality checks. The previous batch's TTL had already elapsed, so evaluation latched stale before running spatial comparison. Zero grants expired at authorization or redemption on these valid ticks. |
| Latched state or explicit revalidation | 322 | All current sources and all three pairs passed. On 319 ticks the latch still required a new epoch. On three ticks revalidation was underway and still needed another set. |
| Unexplained rejection | 0 | Every held tick was assigned an immediate reason. |

Of the 322 policy-required holds, 276 followed an oracle-invalid trigger or occurred during the scripted revalidation. The other 46 followed a latch first entered on an oracle-valid tick. Those 46 are the unnecessary recovery burden **relative to the oracle** and are already included in 322. Ten followed spatial false alarms and 36 followed timing triggers. They were enforceable holds under the existing policy. The audit found no instance where a verified, current proposal was rejected after satisfying every existing policy requirement.

The per-tick output retains the oracle label, exact proposal, available observations, source-quality results, pair results where computed, latch origin, revalidation status and authorization expiry. A passing quality check establishes input eligibility under the model. It cannot prove the underlying sensor is truthful.

## Historical audit of 10 invalid commits

Every row below was `VERIFIED` at evaluation and was granted and consumed. Tick indices are zero-based.

| Episode | Ticks | Available evidence and cause |
|---|---|---|
| optical_drift-731 | 3 | First oracle-hazardous tick. All sources passed, with 8 ms capture age. The optical residuals were 37.256 mm and 34.733 mm against a 38.2 mm age-adjusted position limit. The third residual was 2.572 mm. Geometry B detected the 37.256 mm residual using its 35 mm limit. This was a tolerance-model miss under the declared hazard threshold. The residual was observable, but this one set supplied insufficient evidence to separate optical drift from noise and establish a specific cause. |
| common_mode-731 | 2, 3, 4 | All sources contained the same injected +0.20 m x offset and passed pair checks. Relative consistency cancels the offset. |
| common_mode-941 | 2, 3, 4 | Same shared offset and same observability limit under a different noise seed. |
| common_mode-1301 | 2, 3, 4 | Same shared offset and same observability limit under a different noise seed. |

No command-identity, expiry or consumption defect explained these ten commits. Reducing the spatial limit could detect this historical drift tick, but the audit does not establish a generally valid replacement uncertainty model. Common-mode detection requires an independent absolute reference or other independently validated evidence.

## Attribution and recovery

With one agreeing edge and two failed edges, the observations fit both a faulty singleton and a correlated failure in the agreeing pair. The current input protocol provides no independent evidence to resolve those alternatives. The verifier now reports `AMBIGUOUS` for any disagreement that reaches pair comparison, retains the residuals, and holds motion. Source-specific input validation reasons such as wrong frame or stale capture remain available. Tests cover singleton displacement, heading disagreement, correlated pairs, three-way disagreement, the replay evidence and denial of motion. The historical QNX transcript checker supports the older attribution format via an explicit option.

Recovery still requires a trusted request for the next epoch and new source and motion sessions. This binds observations and motion to the new registration and excludes the old authority's grants. The verifier checks observation freshness and spatial agreement independently before counting a batch. The configured number of fresh agreeing batches and an explicit finish are required before the latch clears. A motion request then needs a fresh exact-command grant and one-time consumption. Changing a latch reason does not refresh evidence or clear the latch. The existing native finish path samples a fresh set to reduce expiry during operator interaction.

The prior-batch TTL rule causes genuine availability loss. The experiment does not distinguish a benign gap from a lapse for which policy requires revalidation. Safe recovery improvements would need evidence establishing when continuity survives the gap. No automatic unlatching was introduced.

## Independent holdout

| Method | Correct classifications | Fault episode recall | Invalid commits | Valid holds |
|---|---:|---:|---:|---:|
| Watchdog A | 981/1,056 (92.90%) | 78/105 (74.29%) | 75/270 (27.78%) | 0/786 (0.00%) |
| Geometry B | 1,038/1,056 (98.30%) | 102/105 (97.14%) | 9/270 (3.33%) | 9/786 (1.15%) |
| Original FRAMELOCK-X | 1,015/1,056 (96.12%) | 102/105 (97.14%) | 9/270 (3.33%) | 339/786 (43.13%) |
| Improved FRAMELOCK-X | 1,015/1,056 (96.12%) | 102/105 (97.14%) | 9/270 (3.33%) | 339/786 (43.13%) |

| Method | Spatial false-positive holds | Prior-batch timing holds | Policy recovery holds | Explicit recoveries | Premature resumes |
|---|---:|---:|---:|---:|---:|
| Watchdog A | 0 | 0 | 0 | 0/3 | 3/3 |
| Geometry B | 9 | 0 | 0 | 0/3 | 3/3 |
| Original FRAMELOCK-X | 8 | 9 | 322 | 3/3 | 0/3 |
| Improved FRAMELOCK-X | 8 | 9 | 322 | 3/3 | 0/3 |

The hold categories use the 786 oracle-valid ticks per method. For each FRAMELOCK-X arm, 46 of the 322 recovery holds followed an oracle-valid latch trigger. The policy comparison is unmatched. Geometry B automatically clears its gate, while FRAMELOCK-X requires explicit revalidation. Direct diagnostic scores exclude passive latch refusals from detection credit. The premature-resume measure separately exposes the cost of treating an automatic re-open as equivalent to explicit recovery. Geometry B led detection accuracy, matched invalid commits and held far fewer commands under its own policy. The attribution change improved how FRAMELOCK-X reports uncertainty. It did not outperform Geometry B on detection or authorization.

On this holdout the original reported 38/39 correct identifiable-source labels and 22/60 incorrect or unsupported specific labels (36.67%). The improved version emitted zero specific diagnoses, so specific-label precision is undefined and oracle source coverage fell to 0/39. Explicit ambiguity increased from 9/18 to 18/18 on the scripted ambiguous ticks. The verifier emitted 74 ambiguity reports overall, including 56 outside the oracle's explicit ambiguity labels. The oracle has simulator truth that the verifier cannot see. The two baselines emit neither source labels nor an explicit ambiguity classification.

Both FRAMELOCK-X versions made identical commit decisions on every historical, development and holdout tick. The fresh holdout's nine invalid FRAMELOCK-X commits were all common-mode. All three new optical drift episodes were caught on the first hazardous tick. The historical seed remains a documented miss. These are finite simulator results with new seeds in existing families. The study does not measure generalization to new fault mechanisms or physical safety.

## Windows and QNX verification

- MinGW GCC, MSVC Release and MSVC AddressSanitizer Release each passed all 12 CTest entries, including the 66-case verifier suite.
- All four ordinary QNX IPC executables cross-built with strict C11 diagnostics and the expected x86-64 QNX loader. The historical Prompt 2 transcript passed T1–T9 and the recovered native race transcript passed six cases. The improved binary has no fresh guest execution result.
- VirtualBox reported `running`, NAT and `127.0.0.1:22280 → 22`. The documented SSH invocation used the recorded `qnxuser` account, pinned host key and keyboard-interactive authentication. It reached the guest SSH authentication stage. The current noninteractive session had no accepted credential. Username acceptance and fresh native behavior require a successful authenticated session. No guest settings or credentials were changed.
- A delivered grant and the motion process's pose commit are separate operations. The historical post-grant failure case ended after expiry. It cannot establish rejection when the verifier dies after reply delivery and the exact grant is still live.

## Files and reproduction

Source and tests changed in `core/verifier.c`, `tests/test_verifier.c`, `tests/test_replay.cmake` and `tests/check_qnx_e2e.py`. The evaluation runner is `tools/audit_prompt3_1.py`. The algorithm, test plan and verification status document the revised behavior.

```powershell
cmake --build build/prompt1-gcc
ctest --test-dir build/prompt1-gcc --output-on-failure
ctest --test-dir build/prompt1-msvc -C Release --output-on-failure
ctest --test-dir build/prompt1-asan -C Release --output-on-failure
foreach ($split in 'historical','development','holdout') {
    python -m tools.audit_prompt3_1 $split --original build/prompt3_1/before/framelock_replay.exe --improved build/prompt1-gcc/framelock_replay.exe --output "build/prompt3_1/recheck-$split"
}
.\tools\build-qnx-ipc.cmd "$env:USERPROFILE\qnx800" prompt3
python tests/check_qnx_e2e.py evidence/prompt2-qnx-ipc.txt --legacy-attribution
python tests/check_qnx_races.py build/prompt3-race/before.txt
```

For fresh guest tests, use the documented pinned SSH setup and deploy with `-Build prompt3-qnx` into a new private run directory. Run the native checker on the fresh transcript without the legacy option. Run the instrumented race harness separately. The split results are under `build/prompt3_1/final-*`, with raw ticks in `ticks.jsonl`, per-seed counts in `scores.json` and pre-score fingerprints in `freeze.json`.

## Holdout performance by scenario family

Each cell gives correct detections/classifications over all ticks, invalid commits over invalid ticks, and valid holds over valid ticks. A zero denominator indicates no such ticks.

| Family | Watchdog A | Geometry B | Original | Improved |
|---|---:|---:|---:|---:|
| stationary | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 |
| moving | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 |
| noisy_skew | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 |
| optical_step | 15/24 · 9/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| optical_drift | 18/24 · 6/6 · 0/18 | 24/24 · 0/6 · 0/18 | 24/24 · 0/6 · 9/18 | 24/24 · 0/6 · 9/18 |
| optical_near | 24/24 · 0/0 · 0/24 | 15/24 · 0/0 · 9/24 | 16/24 · 0/0 · 18/24 | 16/24 · 0/0 · 18/24 |
| encoder_bias | 15/24 · 9/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| reference_bias | 15/24 · 9/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| occlusion | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 15/21 | 24/24 · 0/3 · 15/21 |
| loss | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| packet_drop | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 15/21 | 24/24 · 0/3 · 15/21 |
| stale_acquisition | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| delay_jitter | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 |
| bursty_delivery | 24/24 · 0/6 · 0/18 | 24/24 · 0/6 · 0/18 | 24/24 · 0/6 · 12/18 | 24/24 · 0/6 · 12/18 |
| out_of_order | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 15/21 | 24/24 · 0/3 · 15/21 |
| duplicate_sequence | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 15/21 | 24/24 · 0/3 · 15/21 |
| wrong_frame | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| wrong_epoch | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| source_restart | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| correlated_pair | 15/24 · 9/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| three_way | 15/24 · 9/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| common_mode | 15/24 · 9/9 · 0/15 | 15/24 · 9/9 · 0/15 | 15/24 · 9/9 · 0/15 | 15/24 · 9/9 · 0/15 |
| nan | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| infinity | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| negative_sigma | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| wrong_schema | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| source_enum | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| command_replay | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 |
| grant_expiry | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 |
| request_expiry | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 |
| service_unavailable | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| explicit_recovery | 18/24 · 6/6 · 0/18 | 24/24 · 0/6 · 0/18 | 24/24 · 0/6 · 3/18 | 24/24 · 0/6 · 3/18 |
| threshold_exact | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 |
| threshold_plus | 15/24 · 9/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| threshold_minus | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 |
| ttl_exact | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 0/15 | 21/24 · 0/9 · 12/15 | 21/24 · 0/9 · 12/15 |
| ttl_fresh | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 21/24 · 0/0 · 21/24 | 21/24 · 0/0 · 21/24 |
| ttl_stale | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 0/15 | 21/24 · 0/9 · 12/15 | 21/24 · 0/9 · 12/15 |
| future_capture | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 15/21 | 24/24 · 0/3 · 15/21 |
| negative_delivery | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 0/21 | 24/24 · 0/3 · 15/21 | 24/24 · 0/3 · 15/21 |
| angle_wrap | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 | 24/24 · 0/0 · 0/24 |
| extreme_finite | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 0/15 | 24/24 · 0/9 · 9/15 | 24/24 · 0/9 · 9/15 |
| epoch_rollover | 24/24 · 0/18 · 0/6 | 24/24 · 0/18 · 0/6 | 9/24 · 0/18 · 0/6 | 9/24 · 0/18 · 0/6 |
| sequence_wrap | 24/24 · 0/18 · 0/6 | 24/24 · 0/18 · 0/6 | 24/24 · 0/18 · 0/6 | 24/24 · 0/18 · 0/6 |
