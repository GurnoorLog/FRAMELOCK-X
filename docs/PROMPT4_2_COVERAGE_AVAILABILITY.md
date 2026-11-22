# Prompt 4.2 spatial coverage and availability audit

**Recommendation A. Keep the current witness experimental and opt-in.** The equilateral layout raised the worst core minimum singular value by 5.5%, yet its matched Geometry B arm allowed two additional invalid commands and produced the same number of valid holds. On the current layout, Geometry B with explicit recovery matched strict FRAMELOCK-X on invalid commits, valid holds, and recovery completion. Automatic recovery saved 72 valid attempts and resumed before explicit finish in all 48 scripted windows. The current QNX policy and survey remain in use on the feature branch.

The initial checkout was clean on `feature/independent-spatial-witness` at `edf8403`, with `main` at `07fd70d`. The protected release ZIP has SHA-256 `d245a03c5103ab930303f8ac4e444ae3d33a6e72717f260c9937fc5e2abbcc7f`. This audit uses [witness-v2 evidence](../evidence/witness-v2/freeze.json). Native verifier, IPC, motion authority, historical benchmark files, and original dashboard recordings retain their original contents.

## Range geometry

For position $p=(x,y)$ and landmark $a_i$, the predicted range is $r_i=\|p-a_i\|_2$. Away from a landmark, the row of the position Jacobian is $J_i=\big[(x-a_{ix})/r_i,\ (y-a_{iy})/r_i\big]$. With independently scaled range errors, $W=\operatorname{diag}(1/\sigma_i)$ and $A=WJ$. Its squared singular values are the eigenvalues of $A^\mathsf{T}A$. This uses the nominal 4 mm declared range scale for every sample and landmark, with no attempt to infer distributions or correlations from those scales. Along a unit translation $u$, $\|Au\|_2$ gives the first-order change in normalized ranges per metre. Its weakest direction has gain $s_{\min}$, so $1/s_{\min}$ is the worst first-order translation amplification per unit of normalized range perturbation. $\kappa=s_{\max}/s_{\min}$ is dimensionless and defined at rank two.

At a landmark the norm is nondifferentiable. Collinear look directions can make the Jacobian rank one. For these noncollinear anchors it has rank two wherever all three rows are defined, yet distant look directions approach parallel and the small singular value can approach zero. The heading column is identically zero. Neither the local linear gain nor the live overlay is a position-error bound, confidence percentage, or physical sensor calibration. A 3D pose claim would also require a different measurement model.

The primary 41×41 grid uses 5 mm node spacing over world X and Y in [−0.10, +0.10] m. It contains the frozen native replay, whose known committed X values span 0.004–0.03593 m and Y values span 0.001–0.00929 m, and the new holdout's generated true positions, whose X values span −0.05691–0.09426 m and Y values span −0.02567–0.06230 m. This box describes the trials, with no runtime-enforced operating boundary. The 101×101 stress grid uses 40 mm spacing over [−2, +2] m on each axis. All sampled nodes were rank two. The white crosses identify exact landmark coordinates, which fall between sample nodes and have undefined derivatives. The white squares identify the trial grid. The numerical self-check also tests exact anchor coincidence and rank-one collinear geometry.

![Survey coverage plots](../evidence/witness-v2/coverage.png)

| Survey | Worst core $s_{\min}$, 1/m | Core worst location, m | Core worst κ | Core max gain, mm | Stress worst $s_{\min}$, 1/m | Stress worst location, m | Stress worst κ | Stress max gain, mm |
| --- | ---: | --- | ---: | ---: | ---: | --- | ---: | ---: |
| Current | 262.43 | (0.10, −0.10) | 1.312 | 3.81 | 74.83 | (2, −2) | 5.699 | 13.36 |
| Equilateral, 0.75 m radius | 276.80 | (−0.10, −0.10) | 1.203 | 3.61 | 73.72 | (−2, −2) | 5.788 | 13.56 |
| Rebalanced third landmark | 263.54 | (−0.10, −0.10) | 1.304 | 3.79 | 73.45 | (−2, −2) | 5.810 | 13.62 |

The alternatives are an equilateral triangle with its top landmark at (0, 0.75) m and a shift of the current top landmark from (−0.16, 0.83) m to (0.02, 0.83) m. The development selection criterion maximizes the smallest core-grid $s_{\min}$ among the proposed layouts. It selected equilateral before the holdout. For a descriptive weak-geometry flag, the audit uses a quarter of the ideal equal-uncertainty $s_{\min}=\sqrt{3/2}/0.004\approx306.19$ per metre. Zero core nodes triggered it. The stress counts were 7, 30, and 20 of 10,201 respectively. The flag is an analysis convention without a validated application-error budget. For the current layout along the southeast diagonal, local amplification rises from 3.42 mm at the origin to 6.60 mm at (1, −1) m, 13.36 mm at (2, −2), and 32.49 mm at an illustrative point (5, −5) beyond the plotted area. See the [numeric summary](../evidence/witness-v2/coverage-summary.json).

## Witness-v1 availability

The archived holdout was rerun with its frozen replay executable and manifest. The scenarios, tick traces, and episode CSV matched byte for byte. The original held 40/375 valid commands, strict witness held 185/375, and Geometry B with witness held 88/375. The breakdown below counts valid commands according to the plant oracle. A missing witness can justify withholding a valid plant command under the configured evidence policy.

| Strict witness-v1 hold reason | Valid holds | Explanation |
| --- | ---: | --- |
| Direct spatial false holds | 12 | Injected witness-only range bias. The three other measurements were consistent, and the verifier lacked independent evidence to identify the biased source. Ordinary healthy and healthy-noise episodes contributed zero. |
| Missing witness | 20 | 12 during disconnect and 8 during restoration scenarios before fresh data arrived. |
| Stale witness | 12 | The injected measurement exceeded acquisition TTL. A recent receipt cannot refresh it. |
| Invalid witness calibration | 12 | The calibration ID did not match the enrolled survey. |
| Unobservable survey | 32 | The degenerate test configuration could not supply the required translation constraint. |
| Hold awaiting revalidation | 93 | Scripted faults cleared without a begin/finish exchange. This includes 21 holds after the two shared translation families and 72 after other injected faults. |
| Explicit revalidation pending | 4 | One fresh epoch set had arrived in each restoration episode. The second qualifying set and explicit finish were still due. |
| **Total** | **185** | **12 direct + 76 availability + 97 recovery policy.** |

The strict verifier's extra 97 holds relative to Geometry B in v1 came from the recovery policy. The trace supports 93 holds awaiting a request and four collecting required fresh evidence. It exposes no measured unnecessary runtime processing delay. The original's 40 holds were 24 recovery latches and 16 epoch mismatches induced by the restoration script. In native operation a separate finish action reacquires evidence so the 20 ms decision deadline can be satisfied after an operator delay. The offline trial executes finish immediately after evaluating the second set. This isolates the scheduled recovery cost without relaxing freshness or admitting contradictory evidence by timeout.

## Frozen paired comparison

The [manifest](../evidence/witness-v2/freeze.json) freezes the base commit and replay executable, analysis sources, existing configs and thresholds, layout coordinates, scoring, and seeds. Development used 541, 613, and 727. Holdout used 3079, 3251, 3541, 3761, 4093, and 4373 with 13 cases per seed and eight proposals per case. Each layout receives identical primary observations, commands, true trajectories and injected perturbations. Ranges are recomputed at the layout's own landmarks with the same additive noise realization and biases. The two existing FRAMELOCK-X arms run the actual portable C replay. The alternative placements use Geometry B offline with the same gate and timing policy, and therefore isolate layout effects under that model. There was no holdout retuning.

The explicit Geometry B model latches on a failed observation, requires the scripted new epoch, waits for two qualifying sets, and checks for explicit finish before allowing a proposal. The underlying observation and command checks still enforce packet age, synchronization, epoch, and expiry. The wrapper uses unique, increasing command IDs with one proposal per tick and no retries. It is an offline policy comparison. Command transactions or restart durability cannot be inferred from it. New native restart trials are reported separately below.

| Measure | Original | Strict witness | Geometry B auto | Geometry B explicit | Explicit equilateral | Explicit rebalanced |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Invalid commits / 108 | 90 | 50 | 53 | 50 | 52 | 50 |
| Valid attempts held / 516 | 132 | 156 | 84 | 156 | 156 | 156 |
| Detected fault episodes / 36 | 6 | 20 | 20 | 20 | 20 | 20 |
| Correct direct classifications / 624 | 408 | 487 | 487 | 487 | 485 | 488 |
| Direct spatial false holds / 516 | 0 | 18 | 18 | 18 | 18 | 18 |
| Witness availability holds / 516 | 0 | 66 | 66 | 66 | 66 | 66 |
| Recovery-policy holds / 516 | 6 | 72 | 0 | 72 | 72 | 72 |
| Ambiguity reports / 624 | 18 | 73 | 55 | 55 | 53 | 56 |
| Premature resumes / 48 scripted windows | 0 | 0 | 48 | 0 | 0 | 0 |
| Explicit completions / 48 scripted windows | 6 | 48 | — | 48 | 48 | 48 |
| Rejected finish calls / 96 scripted calls | 90 | 48 | — | 48 | 48 | 48 |
| First resumed proposal, ticks after begin | 1 (6/48) | 1 (48/48) | 0 (48/48) | 1 (48/48) | 1 (48/48) | 1 (48/48) |

Ticks are 50 ms apart. Each scripted recovery path intentionally requests finish on the first fresh set and retries after the second. The 48 first-set denials in each strict arm are the expected accumulation behavior. Strict policy incurred 48 valid holds awaiting the second set and 24 valid holds in two near-threshold families without a scripted recovery. The original received the same recovery requests, including 42 windows where it had no relevant witness evidence and its existing begin conditions prevented that epoch change. Those requests explain 126 of its valid holds. These counts describe the paired script and do not estimate the release's normal unsolicited recovery rate. Geometry B's automatic resumption violated the scripted explicit-finish criterion. Its 48 early resumes were scored on plant-valid attempts, separately from its 53 invalid commits.

The large shared translation was detected on all 18 attempts by each witness arm. All arms missed all 18 shared heading faults and all 18 shifts common to the primary sources and the witness. For 30 mm directional shifts, strict witness and current-layout Geometry B explicit missed 14/18, automatic missed 16/18, equilateral explicit missed 15/18, and rebalanced explicit missed 14/18. For 43 mm shifts, strict and rebalanced explicit missed none, while automatic and equilateral explicit each missed 1/18. The other invalid attempts had a one-source/witness correlated error and were denied by the original primary gate in all arms. Healthy and healthy-noise cases produced zero holds for all arms. The 18 direct false holds in each witness arm were deliberate witness-only bias. The 66 availability holds were 30 missing, 18 stale, and 18 incompatible calibration cases.

In seed order, strict and current-layout explicit had 9, 9, 7, 9, 9, and 7 invalid commits out of 18 per seed. Their valid holds were 25, 25, 28, 25, 25, and 28 out of 86 per seed. Automatic had 9, 10, 8, 9, 9, and 8 invalid commits and 14 valid holds per seed. The two extra equilateral misses occurred on seeds 3251 and 3541. The full [episode CSV](../evidence/witness-v2/episodes.csv) includes all families, seeds, detection counts, recovery durations and resumption delays. The trials share episodes and scoring rules. These small paired counts are descriptive.

## Regression evidence and dashboard

- MinGW, MSVC, and MSVC AddressSanitizer each passed 12/12 CTest cases, including the deterministic replay test, and each passed the portable witness boundary script. The ASan rerun used the Visual Studio ASan runtime on the executable search path.
- The unchanged QNX 8.0 x86-64 binaries were redeployed, and SHA-256 checks matched on the host and guest. Smoke, 66/66 verifier cases, T1–T9, and 7/7 interruption cases passed. The native replay matched 32 logical ticks and 70 safety decisions. Both original and witness guest sessions passed the workbench regression, and the witness-specific guest tests covered fresh recovery, failed evidence, and degeneracy.
- Restart and uncertain completion were verified in both native modes by the controlled after-commit/before-reply scenario with guest seed 731. The client reported unknown until reconciliation. The witness run restarted held with the persisted committed pose `(0.031942881058 m, 0.008223715822 m, 0.016 rad)`. A fresh post-revalidation command advanced the authoritative state to `(0.035926369751 m, 0.009287585094 m, 0.018 rad)`. QNX safety alone writes the committed pose. See the [fresh guest replay](../evidence/witness-v2/native-regression-replay.jsonl).
- The workbench shows a derived equal-range-scale condition number over the audit box, opt-in expected/measured range circles, fit-all and focus-pose controls, and signed per-landmark residuals in millimetres. It keeps the authoritative pose in the foreground and uses the landmarks from the selected native event. The view names the heading limitation. Live disconnection removes live survey evidence.

Chrome passed the native replay, survey controls, legacy playback, captured unknown transaction, live pose agreement and disconnect checks. Layout checks passed at 1440×900, 1920×1080, and 390×844.

![Conditioning overlay and landmark residuals](../evidence/witness-v2/workbench-conditioning.png)

[Live witness disagreement](../evidence/witness-v2/workbench-live.png) · [Mobile survey replay](../evidence/witness-v2/workbench-mobile.png)

## Reproduce

Run from the repository root. The existing Windows builds may be reused because the C runtime is identical to `edf8403`. The analysis plot uses Matplotlib and NumPy. Use a fresh manifest and output paths with a different executable build. The archived freeze pins the exact original executable bytes.

```powershell
$cli = 'build/prompt4_1/gcc/framelock_replay.exe'
$p = 'build/prompt4_2'
python -m tools.witness_experiment holdout --cli $cli --freeze evidence/witness-v1/freeze.json --output "$p/witness-v1-rerun"
python -m tools.coverage_experiment dev --cli $cli --freeze "$p/freeze.json" --output "$p/development"
python -m tools.coverage_experiment freeze --cli $cli --freeze "$p/freeze.json" --output "$p/development"
python -m tools.coverage_experiment holdout --cli $cli --freeze "$p/freeze.json" --output "$p/holdout-a"
python -m tools.coverage_experiment holdout --cli $cli --freeze "$p/freeze.json" --output "$p/holdout-b"
```

Both new holdout runs matched byte for byte. SHA-256 values are `dcfdd713486d0eb6753d26d54ad72db3a64cf7a3e725806783535e1c33cef21e` for the CSV, `cfd15fc87e681c8688f8d8955caf3184f26f28edc0606140b149f088fcb8e230` for paired scenarios, and `84ce315e2aa55078c8f5b5c2cade4e86750eceaae44bdd7c5d2ec7040ff3680f` for tick outcomes. The development run generates the full per-node CSV and plots. See the [witness integration report](PROMPT4_1_WITNESS_REPORT.md) and [workbench README](../dashboard/README.md) for native and browser commands. The captured logs are in `build/prompt4_2`.

The audit changes the standalone coverage runner, workbench presentation and browser assertions, and this report and its versioned evidence. Keep the existing two-set explicit policy. The next trial should predeclare a positioning-error and availability budget and test a scheduled explicit finish on the second fresh native observation. Use additional directional and correlated-error trials before treating the core box or any alternative layout as a release constraint.
