import { readdirSync, readFileSync } from "node:fs";
import { join } from "node:path";

const here = import.meta.dirname;
const themes = join(here, "../themes");
const uiCss = readFileSync(join(here, "../../lib/ui/browser/ui.css"), "utf8");

const required = `bg surface sunken text muted line accent accent-ink accent-soft good good-soft
  warn warn-soft info info-soft danger danger-ink danger-soft`.split(/\s+/);

// Text on the background it's drawn on: WCAG AA asks for 4.5:1.
const pairs = [
  ...["text", "muted", "accent", "danger"].flatMap((ink) => [
    [ink, "bg"],
    [ink, "surface"],
  ]),
  ["text", "sunken"],
  ["muted", "sunken"],
  ["accent-ink", "accent"],
  ["danger-ink", "danger"],
  ["text", "accent-soft"],
  ["good", "good-soft"],
  ["warn", "warn-soft"],
  ["info", "info-soft"],
  ["danger", "danger-soft"],
] as [string, string][];

// The theme's colors, once for each mode it has.
function modes(css: string) {
  const values = new Map<string, string>();
  for (const [, name, value] of css.matchAll(/--([a-z-]+):\s*([^;]+);/g)) values.set(name!, value!);
  const pick = (index: number) =>
    new Map(
      [...values].map(([name, value]) => {
        const both = value.match(/^light-dark\((#\w+), (#\w+)\)$/);
        return [name, both ? both[index]! : value];
      }),
    );
  return css.includes("light-dark(")
    ? [["light", pick(1)] as const, ["dark", pick(2)] as const]
    : [["dark", pick(1)] as const];
}

function luminance(hex: string) {
  const [red, green, blue] = [1, 3, 5].map((at) => {
    const part = Number.parseInt(hex.slice(at, at + 2), 16) / 255;
    return part <= 0.04045 ? part / 12.92 : ((part + 0.055) / 1.055) ** 2.4;
  }) as [number, number, number];
  return 0.2126 * red + 0.7152 * green + 0.0722 * blue;
}

function contrast(one: string, other: string) {
  const [darker, lighter] = [luminance(one), luminance(other)].sort((a, b) => a - b);
  return (lighter! + 0.05) / (darker! + 0.05);
}

describe.each(readdirSync(themes))("%s", (file) => {
  for (const [mode, colors] of modes(readFileSync(join(themes, file), "utf8"))) {
    it(`sets every color in ${mode} mode`, () => {
      const missing = required.filter((name) => !/^#[0-9a-f]{6}$/.test(colors.get(name) ?? ""));
      expect(missing).toEqual([]);
    });

    it(`is readable in ${mode} mode`, () => {
      const faint = pairs
        .map(([ink, paper]) => ({
          ink,
          paper,
          ratio: contrast(colors.get(ink)!, colors.get(paper)!),
        }))
        .filter(({ ratio }) => ratio < 4.5)
        .map(({ ink, paper, ratio }) => `${ink} on ${paper} is ${ratio.toFixed(2)}`);
      expect(faint).toEqual([]);
    });
  }
});

describe("ui.css", () => {
  it("keeps every rule in the ui layer, so an app's own CSS wins", () => {
    const outside = uiCss.replace(/\/\*[\s\S]*?\*\//g, "").trim();
    expect(outside.startsWith("@layer ui {")).toBe(true);
    let depth = 0;
    let closed = -1;
    for (const [at, ch] of Array.from(outside).entries()) {
      if (ch === "{") depth += 1;
      if (ch === "}" && --depth === 0 && closed < 0) closed = at;
    }
    expect(closed).toBe(outside.length - 1);
  });

  it("uses only variables the contract names or it defines", () => {
    const defined = new Set([...uiCss.matchAll(/^\s*--([a-z0-9-]+):/gm)].map((match) => match[1]));
    const used = new Set([...uiCss.matchAll(/var\(--([a-z0-9-]+)\)/g)].map((match) => match[1]!));
    expect([...used].filter((name) => !defined.has(name) && !required.includes(name))).toEqual([]);
  });
});
