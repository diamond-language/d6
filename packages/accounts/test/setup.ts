import "@testing-library/jest-dom/vitest";
import { cleanup } from "@testing-library/react";
import { afterEach, vi } from "vitest";

afterEach(() => {
  cleanup();
  localStorage.clear();
  vi.unstubAllGlobals();
});

// jsdom has no media queries.
window.matchMedia = () => Object.assign(new EventTarget(), { matches: false }) as MediaQueryList;
