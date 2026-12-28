/// <reference types="vitest/config" />
import react from "@vitejs/plugin-react";
import { defineConfig } from "vite";

export default defineConfig({
  plugins: [react()],
  // test/app holds links to the browser files, which import each other as they do in an app.
  resolve: { preserveSymlinks: true },
  test: {
    environment: "jsdom",
    globals: true,
    setupFiles: ["./test/setup.ts"],
    include: ["test/*.test.{ts,tsx}"],
    css: false,
  },
});
