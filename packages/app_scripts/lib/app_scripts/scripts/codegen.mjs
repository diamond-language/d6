// Generates src/gql/ (typed documents) from the API's schema and the graphql(`...`) operations written in src/:
//
//   node scripts/codegen.mjs ../backend/lib/schema.graphql
//
// The schema's path is relative to frontend/. This is a copy of the app_scripts cut's file; change it there, not here.
import { mkdir, readdir, readFile, writeFile } from "node:fs/promises";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { preset } from "@graphql-codegen/client-preset";
// This calls graphql-codegen's core and the client preset directly instead of going through
// @graphql-codegen/cli. The CLI's only extra work here is finding files and parsing them, and its
// dependency chain for that (graphql-tools file loaders, globby, micromatch, braces) is where every
// `npm audit` finding of this project used to come from; braces has an advisory with no patched version.
import { codegen } from "@graphql-codegen/core";
import { buildASTSchema, lexicographicSortSchema, parse, printSchema } from "graphql";

const schemaFile = process.argv[2];
if (!schemaFile) {
  console.error("usage: node scripts/codegen.mjs SCHEMA");
  process.exit(2);
}

const root = path.join(path.dirname(fileURLToPath(import.meta.url)), "..");
const out = path.join(root, "src", "gql");

// Sorted the way graphql-codegen sorts it, so the generated types are in a stable order.
const schemaAst = lexicographicSortSchema(
  buildASTSchema(parse(await readFile(path.join(root, schemaFile), "utf8"))),
);
const schemaDocument = parse(printSchema(schemaAst));

/** Source files under src/ (generated output and tests excluded). */
async function sources(directory) {
  const found = [];
  for (const entry of await readdir(directory, { withFileTypes: true })) {
    const full = path.join(directory, entry.name);
    if (entry.isDirectory()) {
      if (full !== out) found.push(...(await sources(full)));
    } else if (/\.tsx?$/.test(entry.name) && !entry.name.includes(".test.")) found.push(full);
  }
  return found;
}

/** The GraphQL text of every graphql(`...`) call in a file (a formatter may leave a trailing comma). */
function operationsIn(text) {
  return [...text.matchAll(/\bgraphql\(\s*`([\s\S]*?)`\s*,?\s*\)/g)].map((match) => match[1]);
}

const documents = [];
for (const file of (await sources(path.join(root, "src"))).sort()) {
  for (const rawSDL of operationsIn(await readFile(file, "utf8"))) {
    documents.push({ location: file, document: parse(rawSDL), rawSDL });
  }
}

const config = {
  useTypeImports: true,
  enumsAsTypes: true,
  documentMode: "string",
  scalars: { ID: "string" },
};
const sections = await preset.buildGeneratesSection({
  baseOutputDir: out + path.sep,
  presetConfig: { fragmentMasking: false },
  plugins: [],
  schema: schemaDocument,
  schemaAst,
  documents,
  config,
  pluginMap: {},
  pluginContext: {},
  documentTransforms: [],
});

await mkdir(out, { recursive: true });
for (const section of sections) {
  const content = await codegen({
    ...section,
    schema: section.schema ?? schemaDocument,
    schemaAst: section.schemaAst ?? schemaAst,
    importExtension: "",
    emitLegacyCommonJSImports: true,
  });
  await writeFile(section.filename, content);
}
console.log(`generated ${sections.length} files in src/gql from ${documents.length} operations`);
