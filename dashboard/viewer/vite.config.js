import { defineConfig } from "vite";
import { fileURLToPath } from "node:url";
import { createReadStream, createWriteStream } from "node:fs";
import { pipeline } from "node:stream/promises";
import { createGzip } from "node:zlib";
import { join } from "node:path";

const here = file => fileURLToPath(new URL(file, import.meta.url));

export default defineConfig({
  base: "/viewer-assets/",
  plugins: [{
    name: "compress-viewer-wasm",
    async writeBundle({dir}, bundle) {
      for (const name of Object.keys(bundle).filter(name=>name.endsWith(".wasm"))) {
        const path = join(dir,name);
        await pipeline(createReadStream(path), createGzip({level:6}), createWriteStream(`${path}.gz`));
      }
    },
  }],
  build: {
    target: "esnext",
    outDir: here("../../build/real-viewer/web/"),
    emptyOutDir: true,
    assetsInlineLimit: 0,
    license: {fileName: "dependency-licenses.md"},
    rollupOptions: {
      preserveEntrySignatures: "strict",
      input: here("./viewer.js"),
      output: { entryFileNames: "viewer.js" },
    },
  },
});
