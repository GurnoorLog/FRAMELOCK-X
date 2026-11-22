# Three-minute demo storyboard

Use a separate fresh workbench session in the retained QNX 8.0 VM. Rehearse the live steps before recording. The planned time slots are for narration and can include cuts. If switching to evidence from a previous run, keep the mode label visible and say **Replay from QNX** on the recording.

| Time | Show | Say |
|---|---|---|
| 0:00–0:22 | QNX guest console returns `uname -a`. Show the three simulator processes, then the workbench in Live. | “This is an isolated QNX Neutrino guest. The browser is an observer and scenario controller. QNX safety owns the committed pose.” |
| 0:22–0:46 | Choose **Run scenario → Healthy step** twice. Inspect the committed pose and motion event. | “Fresh sources agree. Safety completes one exact transaction per accepted step and returns the committed result.” |
| 0:46–1:16 | Run **Optical registration shift**. Fit the event. Point to the shifted optical sample, failed residual and rejected proposal. | “The synthetic camera registration shifted. The proposed movement is rejected and the committed pose stays fixed. The verifier reports ambiguity about the culprit.” |
| 1:16–1:46 | Run **Begin revalidation**, wait for qualifying observations, then **Finish revalidation**. Show the changed epoch and recovered state. | “Recovery enrolls a new epoch and sessions. Fresh observations must qualify before the explicit finish can clear the hold.” |
| 1:46–2:04 | Run **Healthy step**. Highlight the new committed pose. | “Movement resumes only after recovery, on a newly accepted command.” |
| 2:04–2:32 | Switch to **Replay** or open the recorded native Evidence panel. Show pre- and post-commit interruption results. | “This is recorded QNX evidence. A reply interrupted after commit has an unknown client outcome. Safety restores the committed record and rejects an exact old request.” |
| 2:32–3:00 | Show **Experiments**, the baseline comparison and the common-mode filter. | “Geometry B achieved better classification and held fewer valid commands. FRAMELOCK-X enforces explicit recovery. A shared shift defeated all methods. These are simulator results.” |

If Live becomes unavailable, show that state and explicitly switch to Replay. The recording should preserve the modes and outcome labels. Record a fresh video separately if submitting one. This file is a storyboard.
