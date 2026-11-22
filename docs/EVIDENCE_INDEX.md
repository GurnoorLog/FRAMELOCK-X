# Evidence index

The release evidence was collected from the retained QNX 8.0 x86-64 guest and the Windows build host. Dates and process identifiers in guest logs are measurements from those sessions. Older results remain in their original locations.

| Evidence | Files |
|---|---|
| Fresh ordinary native run | [Guest transcript with smoke, verifier and hashes](../evidence/release/qnx-native.txt) · [T1–T9 checker](../evidence/release/qnx-native-check.txt) |
| Fresh interruption runs | [Race A transcript](../evidence/release/qnx-race-a.txt) · [Race A checker](../evidence/release/qnx-race-a-check.txt) · [Race B transcript](../evidence/release/qnx-race-b.txt) · [Race B checker](../evidence/release/qnx-race-b-check.txt) |
| Preserved release-audit failures | [Timing hold](../evidence/release/qnx-initial-timing-hold.txt) · [First batching harness shell error](../evidence/release/qnx-initial-batch-shell-error.txt) |
| Windows test outputs | [MinGW GCC](../evidence/release/windows-gcc.txt) · [MSVC](../evidence/release/windows-msvc.txt) · [MSVC ASan](../evidence/release/windows-asan.txt) |
| Current verifier on the original frozen input set | [Release rerun summary](../evidence/release/experiment-summary.md) · [Per-episode results](../evidence/release/experiment-results.csv) |
| Original archived comparison | [Prompt 3 v1 summary](../evidence/prompt3/summary.md) · [Raw results](../evidence/prompt3/replay-results.jsonl) · [Manifest](../evidence/prompt3/manifest.json) |
| Workbench capture and release layout | [24-event native recording](../dashboard/demo.jsonl) · [1440×900](../evidence/release/workspace-1440.png) · [1920×1080](../evidence/release/workspace-1920.png) · [Mobile](../evidence/release/workspace-390.png) · [Live](../evidence/release/live-1440.png) |
| Clean-source and live workbench checks | [Validation transcript](../evidence/release/workbench-check.txt) |
| Prior milestone decisions and boundaries | [Verification status](STATUS.md) · [Prompt 3.2 failure](PROMPT3_2_QNX_REGRESSION.md) · [Prompt 3.3 transaction fix](PROMPT3_3_TRANSACTION_FIX.md) |

Windows CTest copies use workspace-relative build paths. Native transcripts retain the original command output. Raw release experiment replay rows and all build logs remain in the local `build/prompt5/` evidence directory. The [judge quick start](QUICKSTART.md) regenerates experiment rows from the public corpus. The claimed release comparison is distinct from the archived version selected in the dashboard's Experiments view.
