// Runs every runnable ```ruby block of docs/guide/ through the browser build, the way the docs
// site's Run button does (tools/docsite/assets/docs.js), and reports blocks whose Run result
// disagrees with the page: an error the page does not show, or an ```output block that differs.
//
//   node tools/docsite/run_guide_wasm.mjs PATH/TO/diamond-wasm.js PATH/TO/diamond.wasm [FILE.md...]
//
// tools/check_doc_examples.d6 checks the same blocks with the native interpreter; this catches
// what only the browser build lacks (files, sockets, subprocesses, threads).
import { readFileSync, readdirSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { resolve } from 'node:path';

const [loaderPath, wasmPath, ...files] = process.argv.slice(2);
if (!loaderPath || !wasmPath) {
  console.error('usage: run_guide_wasm.mjs diamond-wasm.js diamond.wasm [FILE.md...]');
  process.exit(2);
}
const { DiamondRepl } = await import(pathToFileURL(resolve(loaderPath)).href);
const repl = await DiamondRepl.load(readFileSync(wasmPath));
const pages = files.length ? files : readdirSync('docs/guide').filter((f) => f.endsWith('.md')).map((f) => `docs/guide/${f}`);
const NO_RUN = ['<!-- docsite: no-run -->', '<!-- doc-check: skip -->'];
// What the Run panel shows, as lines: output, then the error (docs.js), trailing spaces dropped.
const shownLines = (text) => {
  const lines = text.split('\n').map((line) => line.trimEnd());
  while (lines.length && lines[lines.length - 1] === '') lines.pop();
  return lines;
};
// An error's file:line:col prefix is not part of what the page documents.
const withoutPosition = (line) => line.replace(/^(\S*\.d6:)?\d+:\d+: /, '');

let blocks = 0;
const failures = [];
for (const page of pages) {
  const lines = readFileSync(page, 'utf8').split('\n');
  for (let index = 0; index < lines.length; index++) {
    if (lines[index].trim() !== '```ruby') continue;
    let previous = index - 1;
    while (previous >= 0 && lines[previous].trim() === '') previous--;
    const indent = lines[index].length - lines[index].trimStart().length;
    let close = index + 1;
    while (lines[close].trim() !== '```') close++;
    const code = lines.slice(index + 1, close).map((line) => line.slice(Math.min(indent, line.length - line.trimStart().length))).join('\n');
    let after = close + 1;
    while (after < lines.length && lines[after].trim() === '') after++;
    let expected = null;
    if (lines[after]?.trim() === '```output') {
      let end = after + 1;
      while (lines[end].trim() !== '```') end++;
      expected = shownLines(lines.slice(after + 1, end).map((line) => line.slice(Math.min(indent, line.length - line.trimStart().length))).join('\n'));
    }
    if (previous >= 0 && NO_RUN.includes(lines[previous].trim())) continue;
    blocks++;
    const result = repl.run(code);
    const shown = shownLines([result.output.replace(/\n$/, ''), result.error].filter((part) => part !== '').join('\n'));
    const where = `${page}:${index + 1}`;
    if (expected !== null) {
      const got = shown.map(withoutPosition);
      if (got.join('\n') !== expected.join('\n')) failures.push(`${where}: Run shows ${JSON.stringify(got.join('\n'))}, the page says ${JSON.stringify(expected.join('\n'))}`);
    } else if (result.status !== 0) {
      failures.push(`${where}: Run fails: ${result.error.split('\n')[0]}`);
    }
  }
}
failures.forEach((failure) => console.log(failure));
console.log(`guide Run check: ${blocks} blocks, ${failures.length} failures`);
process.exit(failures.length ? 1 : 0);
