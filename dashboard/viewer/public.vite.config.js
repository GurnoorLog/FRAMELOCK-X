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
      const path = here("../demo.jsonl");
      this.addWatchFile(path);
      const capture = await readFile(path, "utf8");
      const frames = capture.trim().split("\n").map(line => JSON.parse(line));
      const [healthy, fault, recovery, confirmed, resumed] = [5, 6, 8, 11, 12].map(i => {
        const {action, time_ns, decision, motion, result} = frames[i];
        return {
          action, time: time_ns - frames[0].time_ns, state: result.state,
          reason: decision?.reason, separation: decision?.ab_m, limit: decision?.ab_limit_m,
          applied: motion?.applied, sets: result.recovery,
        };
      });
      return "export default " + JSON.stringify({healthy, fault, recovery, confirmed, resumed});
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
