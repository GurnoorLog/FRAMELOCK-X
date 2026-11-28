import { defineConfig } from "vite";
import { fileURLToPath } from "node:url";

const here = file => fileURLToPath(new URL(file, import.meta.url));

export default defineConfig({
  base: "/viewer-assets/",
  resolve: {
    alias: {
      "@foxglove/studio-base/components/Stack": here("./upstream/foxglove/Stack.tsx"),
    },
  },
  esbuild: { jsx: "automatic" },
  build: {
    target: "esnext",
    outDir: here("../../build/real-viewer/web/"),
    emptyOutDir: true,
    assetsInlineLimit: 0,
    license: {fileName: "dependency-licenses.md"},
    rollupOptions: {
      preserveEntrySignatures: "strict",
      input: here("./viewer.jsx"),
      output: { entryFileNames: "viewer.js" },
    },
  },
});
