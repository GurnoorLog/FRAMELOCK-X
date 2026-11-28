# Upstream UI integration

The browser workbench embeds the Rerun WebViewer as a native Wasm canvas. The existing FRAMELOCK-X JavaScript controller passes selection, connection, and recording information into a small React integration. React renders the reused Foxglove controls alongside the canvas. Rerun's Rust and egui code controls the viewport, views, selection, and playback inside the canvas.

| Source | Pin | Role |
| --- | --- | --- |
| [Rerun](https://github.com/rerun-io/rerun/tree/f346ba2728b9f55afdfd5afdb2b976fecb98dcdd) | `f346ba2728b9f55afdfd5afdb2b976fecb98dcdd` | `@rerun-io/web-viewer` and `rerun-sdk`, both `0.44.0` |
| [Official embed API](https://rerun.io/docs/viewer/integrations/embed-web) | API validated against the installed `0.44.0` declarations | WebViewer lifecycle, native playback, schema and export |
| [Official web example](https://github.com/rerun-io/web-viewer-example/tree/abcdb45e06fd33640620308fe183eab3a572445d) | `abcdb45e06fd33640620308fe183eab3a572445d` | Reference for hosting Wasm and rendering into a parent element |
| [Official custom webpage example](https://github.com/rerun-io/webpage_example/tree/91da4281c5aa27dc1c6584acaeebc6b0d0a2f5aa) | `91da4281c5aa27dc1c6584acaeebc6b0d0a2f5aa` | Reference for embedding alongside application controls |
| [Historical Foxglove Studio archive](https://github.com/AD-EYE/foxglove-opensource/tree/a65add813d0c1271a21a023a08fd66252dc9a054) | `a65add813d0c1271a21a023a08fd66252dc9a054` | Three original React components |

| Historical `packages/studio-base/src/components/` module | Local file | Use |
| --- | --- | --- |
| `Stack.tsx` | `dashboard/viewer/upstream/foxglove/Stack.tsx` | Toolbar flex layout |
| `PanelToolbar/ToolbarIconButton.tsx` | `dashboard/viewer/upstream/foxglove/ToolbarIconButton.tsx` | RRD and RBL export buttons and tooltips |
| `EmptyState.tsx` | `dashboard/viewer/upstream/foxglove/EmptyState.tsx` | Loading, offline, and unavailable states |

`viewer.jsx` imports all three modules. Vite resolves the internal Studio `Stack` import to the vendored file. React 18.2.0, MUI 5.15.6, Emotion, and tss-react are locked in `dashboard/viewer/package-lock.json`. The full `PanelToolbar`, `PanelToolbarControls`, and `PanelLayout` depend on Studio's PanelContext, Workspace and CurrentLayout providers, panel catalog, and docking state. Extracting those features would also require those providers and the Studio application lifecycle. Rerun already owns the central spatial, chart, timeline, and selection panels. The FRAMELOCK-X shell owns QNX controls and diagnostics.

The browser build uses Node 20.19+ or 22.12+, Vite 7.3.1, and a WebAssembly and WebGL-capable browser. The optional gateway adapter uses Python 3.11+ and the pinned SDK. The browser and gateway run on the host and all native simulator execution stays in QNX.

Foxglove's original file notices and MPL-2.0 license ship beside the files. The workbench provides the exact Covered Software source through `/viewer-source/` and exposes third-party notices from the toolbar. Rerun's original MIT and Apache-2.0 license files are included and available from the same local gateway. Vite emits notices for bundled npm dependencies. Packaging for distribution must preserve the notices and corresponding source access. The archive supplies historical source only.
