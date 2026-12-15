# FRAMELOCK-X signature UI

The public site now has a lightweight landing page at / and the native Rerun workbench at /demo/. Both are static Vite entries. The original viewer, RRD, blueprint and native simulator retain their existing formats. The landing screenshot shows the previous production deployment at the recorded fault.

## Design decisions

Installed UI UX Pro Max with the Codex installer. The generated master and JSON token export are in this directory. The supplied query returned an interactive experience with a dark HUD palette, Exo, and Roboto Mono. The implementation uses its dark surface and high-contrast hierarchy, its keyboard and reduced-motion recommendations, and tabular measurement text. Mint and amber replace the proposed launch blue and destructive red for confirmed and held states. System sans and system mono replace remote fonts. The primary action opens the demo immediately. The native residual plot and event table provide the trend and exact event evidence. The design omits HUD effects, animation choreography, and duplicate charts.

## Evidence mapping

The Vite build projects only the selected checkpoint times, native states, reasons, recovery counts, motion applied flags and residuals from dashboard/demo.jsonl. These are the same source frames used by the frozen fault recording. Recorded checkpoints seek the existing elapsed-time timeline. The guide describes the last explicitly selected checkpoint. Native timeline scrubbing remains independent and continues to show per-frame truth. The witness replay uses its own native event timeline and description.

The public build has no connection to the QNX guest. Run npm --prefix dashboard/viewer run build:public to build and use node dashboard/test-browser.mjs --public-replay --hardware against a static server serving build/public-replay.
