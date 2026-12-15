import { readFile } from "node:fs/promises";
import { defineConfig } from "vite";
import { fileURLToPath } from "node:url";

const here = path => fileURLToPath(new URL(path, import.meta.url));

export default defineConfig({
  root: here("./public-replay"),
  plugins: [{
    name: "public-recording-evidence",
    resolveId(id) {
      if (id === "virtual:demo-evidence") return "\0" + id;
    },
    async load(id) {
      if (id !== "\0virtual:demo-evidence") return;
      async function project(source, start) {
        const path = here(source);
        this.addWatchFile(path);
        const capture = await readFile(path, "utf8");
        const frames = capture.trim().split("\n").map(line => JSON.parse(line));
        const origin = frames.find(frame => Number.isSafeInteger(frame.time_ns))?.time_ns;
        return frames.slice(start).map(({action, time_ns, decision, motion, result}, i) => {
          const previous = frames[i + start - 1]?.result;
          const unchanged = motion?.applied === 0 && result.outcome === 0 && previous?.outcome === 0
            && ["x_m", "y_m", "heading_rad"].every(key => Number.isFinite(result[key]) && result[key] === previous[key]);
          return ({
          index: i + start, action, time: Number.isSafeInteger(time_ns) ? time_ns - origin : null,
          state: result.state,
          reason: decision?.reason === "AMBIGUOUS" ? decision.reason : result.reason,
          separation: decision?.ab_m, limit: decision?.ab_limit_m,
          applied: motion?.applied, sets: result.recovery, outcome: result.outcome, unchanged,
          pose: result.outcome === 0 ? [result.x_m, result.y_m] : null,
          });
        });
      }
      const fault = await project.call(this, "../demo.jsonl", 6);
      const witness = await project.call(this, "../../evidence/witness-v1/native-replay.jsonl", 0);
      return "export default " + JSON.stringify({fault, witness});
    },
  }],
  build: {
    outDir: here("../../build/public-replay"),
    emptyOutDir: true,
    assetsInlineLimit: 0,
    license: {fileName:"dependency-licenses.md"},
    rollupOptions: {input: [here("./public-replay/index.html"), here("./public-replay/demo/index.html")]},
  },
});
