# Final release audit

**Verdict: READY for manual submission as an open-source simulator prototype.** The source release, current native evidence and draft submission materials are prepared. No publication or submission was performed.

## Engineering findings

FRAMELOCK-X is a single-operator research simulator. The portable C11 verifier checks input shape, source identity, capture order and age, uncertainty, registration and pairwise consistency. The native QNX safety service serializes the command, checks the exact epoch/session/ID and payload, consumes inside its deadline, then publishes the authoritative pose via a same-directory rename. A completed reply describes the commit. Lost replies are reconciled against the last committed record. A restart blocks further movement until the explicit new-epoch workflow completes.

1. The first repeated native run had a roughly 290 ms gap during recovery between separate command-client launches. The capture TTL is 150 ms, so the service held and the T7 checker failed. The release CLI can send multiple ordinary actions in one process. The test harnesses batch contiguous actions and preserve the same requests, order, deadlines, and assertions. The first edit also exposed the guest shell's empty-argument behavior with unset-parameter checking. The harness now handles an empty list explicitly. Both initial transcripts remain in the evidence.
2. The experiment runner required Git metadata at the end of a successful run. It now records absent Git metadata as null/empty for an exported source tree. Git attributes preserve the bytes hashed by the frozen corpus across Windows checkouts.
3. The workbench previously drew proposed and rejected locations alike and grouped unavailable and unknown transaction outcomes together. The spatial view now marks rejected proposals distinctly, has a selected-event fit and reset, and distinguishes unavailable submission from an interrupted acknowledgment. Mode, QNX status, and replay cursor are independent. The archived experiment version is labeled explicitly. Invalid imported coordinates outside the supported plotting domain are excluded from viewport fitting and the recording is rejected if its authoritative pose is outside that domain.

## Regressions actually run

| Area | Final result |
|---|---|
| Windows clean builds | MinGW GCC, MSVC Release and MSVC AddressSanitizer passed 12/12 each, including deterministic replay and malformed-input rejection. |
| Native builds | QNX SDP 8.0 cross-built ordinary and instrumented IPC, smoke and verifier executables, and the workbench adapter. Verified x86-64 ELF and the QNX loader. |
| Fresh guest executions | Smoke and 66/66 verifier cases passed. Ordinary T1–T9 passed with 32 matching motion ticks and 70 matching safety decisions across seed-731 repeats. Both interruption runs passed 7/7. Each of the three deployments matched 7/7 guest and host SHA-256 digests. |
| Workbench | Browser verified playback, seeking, synchronized inspection, event fit/reset, experiment filtering, source modes and Live fault/recovery flows. At the tested live tick, the displayed pose matched the direct QNX authority snapshot to all five displayed decimal places. A separate guest run verified the fault controls, authority disconnect, lost reply and restart reconciliation. |
| Screenshots | Reviewed current Chrome screenshots at 1440×900, 1920×1080 and 390×844. The default desktop inspector fits at 1440×900, with no horizontal overflow at the tested widths. |
| Independent source reproduction | A clean source snapshot without local Git state or guest credentials built from scratch and reproduced 12/12 portable tests, HTTP startup, 24 recorded events and 528 archived holdout rows. |
| Experiment reproducibility | The current binary produced byte-identical CSV, JSONL and summary files in two executions. The clean-source copy reproduced those outputs. The archived Prompt 3 input and output digests remained unchanged. |

See the [evidence index](EVIDENCE_INDEX.md) for fresh logs, screenshots, and the preserved failed attempts.

## Experimental interpretation

On the current rerun of the original frozen 44-family input set, Geometry B classified 1,039/1,056 ticks correctly versus 1,016/1,056 for FRAMELOCK-X. Both detected 102/105 fault episodes. Geometry B recorded 9/270 invalid commits and blocked 8/786 oracle-valid commands. FRAMELOCK-X recorded 10/270 invalid commits and blocked 337/786 oracle-valid commands. Geometry B automatically resumes after its gate clears. FRAMELOCK-X completed 3/3 explicit recoveries with no premature resume under the scripted policy. This recovery difference contributes to the large availability cost and prevents treating every valid hold as a detector error.

All arms missed the nine common-mode fault ticks. Agreement between two sources cannot establish which source failed when failures may correlate. The revised verifier reported ambiguity on all 18 labeled ambiguous ticks and emitted no specific source diagnoses. The archived Prompt 3 v1 numbers shown in Experiments predate the timing and attribution corrections. The [release rerun](../evidence/release/experiment-summary.md) uses the current verifier, and [Prompt 3.1](PROMPT3_1_ENGINEERING_REPORT.md) separately documents its independent holdout.

## Reproduction and boundary

Start with the [judge quick start](QUICKSTART.md). Replay, dashboard, host tests and comparison scoring run without a guest. Native and Live checks require a licensed QNX SDP installation, an x86-64 guest, and a verified SSH identity. The historical pre-3.1 verifier executable predates the first Git checkpoint, so a public source copy reproduces current scores and verifies the archived bytes. It cannot rebuild the original binary from a committed revision.

The project assumes a trusted private guest directory, a single safety writer and serial scenario requests. Process-local validation and atomic rename were tested. Power-loss durability, corrupted storage, worst-case end-to-end Linux/Windows/QNX scheduling, and physical hard real-time bounds remain unverified. Native ground truth is simulated. This work provides no real-robot safety assurance or medical certification. The measured contribution is the QNX integration of spatial integrity checks, authoritative simulated motion transactions, and explicit recovery.

## Submission and release hygiene

The [README](../README.md), [architecture diagram](ARCHITECTURE.md), [MIT license](../LICENSE), [Devpost draft](DEVPOST_DRAFT.md), and [three-minute storyboard](DEMO_STORYBOARD.md) are prepared. The local Git checkpoint preserves the earlier engineering checkpoint and history. The local history includes an author email. The public source ZIP is a tree export with no Git metadata. Use the ZIP tree to initialize separate public history if desired. No QNX SDK binaries, target images, license certificates, private SSH keys, or credential files are included.

Remaining manual work, in order of submission priority:

1. Record the three-minute walkthrough from an authorized guest and review the Live and Replay labels in the edit.
2. Create or update the public source repository from the reviewed export and enter its URL and video in Devpost. Submit manually after reviewing the final form.
3. If extending beyond the simulator, design and verify storage-durability, clock, and independent-reference assumptions for the intended platform before making stronger claims.
