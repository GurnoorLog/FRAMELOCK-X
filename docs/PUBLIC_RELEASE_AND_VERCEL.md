> Current public replay is available at [FRAMELOCK-X Studio](https://framelock-x.vercel.app/demo/). The deployed precision frontend was verified at commit `e5afe89f990f01d478d8213f53b7e626821e528f`. The sections below preserve the original publication audit.

# FRAMELOCK-X public release

The publication target is [GurnoorLog/FRAMELOCK-X](https://github.com/GurnoorLog/FRAMELOCK-X) on `main`. The release builds on verified judge source `1056aa1`. Its publication history preserves the existing GitHub initial commit and local project ancestry. Local baseline `07fd70d` and witness checkpoint `529a317` are retained.

## Public replay build

The Vercel configuration uses the repository root, `npm --prefix dashboard/viewer ci`, and `npm --prefix dashboard/viewer run build:public`. The static output is `build/public-replay`. The viewer uses Rerun 0.44.0, locally served JS and Wasm, and the original demo RRD and RBL. The optional witness RRD comes from the checked-in native witness capture. The site exposes static files and playback controls. The local QNX control gateway has a separate entry point and build.

Versioned JS and Wasm are immutable. The build emits approximately 74 MB of raw Wasm. Its gzip equivalent is approximately 19.1 MB. The raw asset is below the documented 100 MB Hobby CLI source upload limit. Hosted MIME, transfer compression and account limits require production verification. [Vercel platform limits](https://vercel.com/docs/limits)

The default recording opens at the optical registration fault. QNX measured approximately 202.5 mm of encoder–optical disagreement against a 35.1 mm limit and held the authoritative pose. The source [Rerun report](FINAL_RERUN_PRESENTATION.md) documents the recording, result, and limitations. The [video storyboard](DEMO_STORYBOARD.md) is available for recording.

## Audit and verification

The outgoing audit inspected 14 ancestor commits across both histories, with 245 unique historical path and blob pairs, plus publication files. It checked credential patterns, excluded paths, executable signatures, and VM or SDK artifacts. Local Chrome passed desktop fault replay, mobile witness switching, Wasm MIME, blueprint download, and the absence of QNX action controls and API requests. The included public browser test can be aimed at a hosted deployment using `WORKBENCH_URL` and `node dashboard/test-browser.mjs --public-replay --hardware`.

The project uses the [MIT license](../LICENSE). The public web bundle uses Rerun under MIT or Apache-2.0. Archived Foxglove source retains its MPL-2.0 notices. [Third-party notices](../dashboard/viewer/THIRD_PARTY_NOTICES.md)

## Deployment status

Vercel project requested: `framelock-x`, connected to GitHub `main`. The CLI rejected its saved credential, and this session exposed no callable Vercel connector. A production URL and Vercel team binding remain unverified. Local replay passed. Hosted HTTPS, public access, browser interactions and CDN behavior remain pending.
