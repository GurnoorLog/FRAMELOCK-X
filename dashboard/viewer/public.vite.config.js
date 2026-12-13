import { defineConfig } from "vite";
import { fileURLToPath } from "node:url";

const here = path => fileURLToPath(new URL(path, import.meta.url));

export default defineConfig({
  root: here("./public-replay"),
  build: {
    outDir: here("../../build/public-replay"),
    emptyOutDir: true,
    assetsInlineLimit: 0,
    license: {fileName:"dependency-licenses.md"},
  },
});
