/// <reference types="vitest/config" />
import react from "@vitejs/plugin-react";
import { defineConfig } from "vite";

// The gallery is for looking at the components while changing them; the cut ships only lib/.
export default defineConfig({
  root: "gallery",
  plugins: [react()],
  build: { outDir: "../dist", emptyOutDir: true },
  test: {
    environment: "jsdom",
    globals: true,
    setupFiles: ["./test/setup.ts"],
    include: ["test/**/*.test.{ts,tsx}"],
    css: false,
  },
});
