# Language server

`d6-lsp` is d6's Language Server Protocol server. It is built from `lsp/*.c` plus the same
compiler and VM sources as every other d6 binary, and speaks LSP's `Content-Length`-framed
JSON-RPC over stdio, the transport every mainstream editor can launch a language server
with. The JSON parser, the framing and the protocol handling are written in C with no
dependencies beyond the rest of the repository's.

## Building and connecting an editor

```sh
make lsp
```

That builds `build/diamond-lsp`, with `build/d6-lsp` linked to it. Point your editor's
custom language server setting at that binary for `.d6` files. Stdio is the only
transport, so there is no `--stdio` flag. How to register a server is editor-specific;
see your editor's LSP client documentation.

The bundled VS Code extension (`editors/vscode/extension.js`, see
`editors/vscode/DEVELOPMENT.md`) has its own small client. It connects hover,
go-to-definition, document symbols, completion and workspace symbols, and sends `.div`
templates for diagnostics. It doesn't yet connect references, rename or formatting, which
other editors' clients can use.

## Protocol limits

- An incoming message body can be at most 64 MiB.
- A frame needs exactly one `Content-Length` header holding an unsigned decimal byte
  count. Malformed, duplicate and oversized lengths are rejected.

The debug adapter and the VM's debug control channel use the same limit and checks.

## Positions

The compiler counts columns in bytes; LSP counts UTF-16 code units by default. An `é` is
two bytes and one UTF-16 unit, and an emoji can be four bytes and two units.

`lsp/position.h` converts editor positions to byte columns before looking anything up, and
converts every returned range using the text of the file it belongs to. A definition,
reference or diagnostic in a required file uses that file's text.

## Capabilities

`initialize` advertises:

| Capability | Value |
|---|---|
| `textDocumentSync` | `1` (Full) |
| `hoverProvider`, `definitionProvider`, `documentSymbolProvider` | `true` |
| `completionProvider` | `{}`, with no trigger characters (see [Completion](#completion)) |
| `workspaceSymbolProvider`, `referencesProvider`, `renameProvider` | `true` |
| `documentFormattingProvider`, `documentRangeFormattingProvider` | `true` |

From the request it reads only `workspaceFolders[0]` or `rootUri`: the directory that
workspace symbols and references search.

`shutdown` and `exit` follow the usual lifecycle: `exit` exits with status 0 if `shutdown`
came first, and 1 otherwise. Any other request gets a `MethodNotFound` (-32601) error, and
any other notification is ignored.

## How documents are compiled

A document is compiled the same way `d6` compiles a file:

- `require`d files are resolved and bundled in, then `lib/core.d6` is prepended, with a
  `#line 1` reset so the prelude's line numbers never reach a reported position.
- Positions are mapped back through the bundle's segment table
  (`diamond_resolve_diagnostic_location`, shared with the command line's error printing),
  so they land on the right line of the right file even after a required file's content
  shifts everything below it.
- A `require` of a file that is also open uses its live buffer, saved or not. The loader
  asks the open-document table for each required path before reading the disk. Only the
  server does this; the command line and REPL always read from disk.
- Editing an open dependency re-diagnoses everything open that requires it, directly or
  through other files, using the edited buffer.

Hover, definition, document symbols and references need the document to compile cleanly.
When it doesn't, they return `null` or nothing rather than a stale answer, and the
document's diagnostics say why. Completion repairs the text being typed first (see
[Completion](#completion)).

## Diagnostics

`textDocument/didOpen`, `didChange` and `didClose` recompile the document's full text
(there are no incremental edits) and publish `textDocument/publishDiagnostics`.

- The compiler stops at its first error, so a publish holds at most one diagnostic. An
  empty list means the document compiles.
- If the error is in a `require`d file, a second publish goes to that file's URI, while
  the open document's own publish reports it clean. That happens when the requiring
  document changes, and when the dependency itself is edited (see above).

## Hover, definition, and document symbols

`textDocument/hover` (`lsp/hover.c`), `textDocument/definition` (`lsp/definition.c`) and
`textDocument/documentSymbol` (`lsp/document_symbol.c`) work on declarations whose name
always means one thing: top-level functions (d6 has no overloading), classes, modules and
interfaces. The compiler records where each is declared for these handlers to use.

### Hover

- Hover shows a function's signature (parameter types, optional parameters, return type),
  or `class Name`, `class Name < Superclass`, `struct Name`, `sealed class Name`,
  `module Name` or `interface Name`. On a type alias it shows the declaration line,
  `type Num = Int | Float`.
- On a function or method's declaration name, it shows the signature declared at that
  exact spot: instance, singleton, module, nested, setter and reopened-class definitions
  alike. A same-named method in another class, or a top-level function, doesn't take its
  place.
- Method signatures show required, optional, variadic and block parameters, singleton
  methods included.
- A local variable is hoverable when the compiler knows its type at that point, shown
  from the owning function's type table: Callables, collections, primitives, class
  instances and unions. An inferred local (`count = 1`) shows its single known type
  (`Int`); a collection whose element types were lost shows just `Array` or `Hash`.
- A local assigned exactly once from a built-in constructor (`started = Time.now()`)
  shows that native type (`Time`), and one assigned once from a class name
  (`kind = Point`) shows `Class`.
- A local shadows every global of its name: a local `e` is a local, not the prelude's
  `e()`. A local with no known type shows nothing.

### Go to definition

- Definition returns a `Location`, which may be in another file pulled in by `require`.
- At a function or method declaration it returns that declaration's name; a setter's range
  includes the trailing `=`.
- At an explicit receiver call such as `pet.shared()`, it resolves the method before any
  same-named top-level function or local. An unknown receiver or a missing method returns
  nothing, rather than an unrelated global function. Bare calls look up top-level
  functions as usual.
- `ClassName.new(...)` goes to the instance `initialize`, inherited or imported ones
  included. A class with no written initializer (a generated struct constructor, say) goes
  to the class declaration. A nested class goes to the name written at its declaration.
- A type alias name goes to the name in its `type` declaration.

### Document symbols

Document symbols list every top-level function, class, struct (`Struct`), module, interface
and type alias (`TypeParameter`) declared in the document itself: not the prelude, and not required files (each has its own outline).
`range` and `selectionRange` are both just the name, since nothing records a
declaration's full extent.

## Receiver resolution

Hover, definition and completion also resolve `receiver.method(...)` through
`lsp/receiver.c`, for receivers whose class can be known without full type inference. The
lookup walks each candidate class and its superclasses, like the VM's own method lookup.
Any receiver it can't resolve gets the ordinary "not found" result, never a guess.

### Receiver forms

- A class name: `Author.find`.
- `self`, inside an instance method or a `def self.x`.
- A module-qualified class name: `Shapes::Table.new().describe()`,
  `Outer::Inner::Deep.new().dive()`, including explicit generic construction such as
  `Records::Box[Models::Pet].new(...).value().`. Names match by their full path, and
  whitespace around `::` is fine. Qualified names also work inside nested class and Array
  type arguments.
- A module singleton method's result (`Shapes.build().describe()`, from `def self.build`
  or `module_function`), like a top-level function's. A module call with no resolvable
  return stays unresolved.
- A local known at the cursor to hold `ClassName.new(...)`. Reassignment changes the
  answer only after the assignment.
- A parameter, or a local set from one, with a union annotation (`pet: Dog | Cat`), or a
  control-flow join the compiler can represent, such as
  `pet = flag ? Dog.new() : Cat.new()`.
- An instance variable, when every assignment to that field agrees on one class.
  Conflicting or unknown assignments leave it unresolved.
- Grouping parentheses around any of these.
- Repeated indexing from a local typed as a nested `Array`, down to its class element
  type; likewise for a call that returns a structurally known Array.

### Union receivers

A union receiver resolves against *every* member class that defines the method:

- hover shows one signature when they all agree, or `ClassName#signature` for each when
  they differ;
- definition returns a `Location[]` when there is more than one match;
- completion lists every candidate's methods, without removing duplicates.

Unions come from annotations, or from `if`/`unless` and ternary joins where every path has
a known type. Compiler-made unions stay advisory: they can prove a compatible annotation
and drop its runtime check, but an incompatible one keeps the runtime check rather than
becoming a compile error.

A union receiver can also supply an Array-returning method whose candidates return
different element types: if imported factories return `Array[Pet]` and `Array[Leaf]`,
`factory.pets()[0].` offers methods from both. Nested indexing and the Array transforms
below keep each candidate's type, and generic methods apply their own bindings first.
Every candidate must support the whole chain; a missing method or an unknown, nullable or
mismatched result leaves it unresolved.

### Generic receivers

Generic calls resolve when their class bindings are given explicitly (as class unions, or
nested `Array` shapes ending in one) or can be inferred:

- from an argument whose parameter is exactly the type variable;
- through matching parameterized shapes: `Array[T]` against a local `Array[Pet | Leaf]`,
  or `Hash[String, T]` against `Hash[String, Pet | Leaf]`;
- from constructor arguments, joining class unions, including a parent's repeated
  parameter such as `Point[T] < Pair[T, T]`.

A constructor keeps its child-only parameters, fixed parents included. An inherited
constructor that leaves a child binding unknown stays unresolved unless explicit type
arguments supply it. Conflicting invariant arguments, and shapes the editor can't
represent, stay unresolved too.

### Nullable values and guards

A direct `Hash[K, V]` lookup followed by `.` stays unresolved, because its result is
`V | Nil`. A local assigned from such a lookup keeps that nullable type. These make it
resolvable:

- **Safe navigation.** The receiver left of `&.` resolves through its non-nil view: a
  `T | Nil` local or parameter, a call declared `-> T | Nil`, and a final Hash lookup
  (`pets["rex"]&.`) all resolve as `T`. Only that outermost receiver drops `Nil`:
  `a&.b()` is itself nullable, so `a&.b().` stays unresolved while `a&.b()&.` resolves.
- **Nil guards.** After `pet = pets["name"]`, `pet` resolves inside `if pet != nil` and
  `unless pet == nil`, in the `else` of `if pet == nil`, and after
  `return if pet == nil`. Compound conditions follow the compiler's `&&`/`||` rules.
- **Truthiness guards** (`if pet`, `unless pet`, negation, `return unless pet`). The truthy
  view drops `Nil`; `Bool` stays in both views, since it includes `false`. So a
  `Pet | Bool | Nil` doesn't resolve as `Pet` inside `if pet`.
- **Short-circuits.** `pet && pet.bark()` uses the truthy view for its right side, and
  `pet == nil || pet.bark()` the non-nil view.

On a declared type, guards give checked compiler facts (see
[types and errors](types-and-errors.md)); on an inferred one they help only the editor.
Nil and uncertain branches, joins and reassignment restore their own facts, and an
unchanged guarded view rejoins the original nullable type, so repeated guards work.

### Call results and factories

Call results can be receivers in turn: `Branch.new().leaf().ping()`,
`make_branch().leaf()` and `Factory.build().leaf()` resolve through each link's return
type.

- An explicit class or class-union return annotation is used first. `Class.new()` always
  returns its class.
- With no annotation, a simple body's inferred return is used
  (`def make_branch() = Branch.new()`).
  - A body that ends in an `if` or `case` over different classes gives a union.
  - Explicit `return` statements across branches add their types to the union.
  - Every reachable return must be known: an unknown early return or final value stops
    inference. Returns inside nested definitions or blocks don't count, and nonlocal block
    returns stay unresolved.
  - Wrappers and imported factories pass inferred types through.
- A generated `attr_reader` with no annotation returns a class when every write to its
  field, across every ancestor and every reopening, has that same class.
  - Inherited readers resolve against the receiver's class, so sibling subclasses that set
    the field differently each resolve.
  - Conflicting writes, generated writers, and parent/child initializers that disagree
    leave it unresolved.
- Generic functions and methods infer the same way once their type variables are bound. If
  any binding stays unknown, nothing is inferred.
- On a union receiver, every arm must have the method with a usable return, or the chain
  stops.

An inferred result also survives assignment to a local (`pet = build_pet(); pet.bark()`),
including from singleton and instance methods and through `require`, and survives capture
by a closure. `if`/`unless`, `case` and loop joins keep it only when every path (including
a loop's zero-iteration and `break` exits) carries the same type; otherwise it is cleared.

**Inferred types are tooling-only.** They never become checked compiler types, add or
remove runtime checks, select opcodes, or satisfy typed structural interfaces, so they
can't change how a program behaves. Explicit annotations always win.

### Collection results

The editor keeps an inferred element type for:

- Array literals, including nested literals and mixes of known and inferred classes;
- spreads such as `[first, *make_pets(), last]`, joining the prefix, spread and suffix;
- indexing an inferred Array result, directly or through a local, at any depth;
- `reverse`, `uniq`, `compact`, `take`, `drop`, `sort`, `sort_by`, `select` and `reject`,
  through chains, locals and wrappers, with or without a `do` block (a filter or sort
  callback can't change the elements);
- `map` and `flat_map`, from the block's inferred result
  (`pets.map() do |pet| build_pet() end`), or from a bare unannotated function name
  (`pets.map(make_pet)`). A block whose result is unknown, declared, or varies through an
  early `return` or `next` leaves the result unresolved.

A block passed to a native collection method (`each`, `map`, `select`, ...) over a
collection with an inferred element type gets parameter types from it, so
`pets.each() do |pet| pet.bark() end` completes. Checked block parameter types take
priority when the receiver has any.

Any unknown element leaves the result unresolved. A copy made by a transform has its own
identity: writing to the source doesn't clear the copy's type, while an indexed write or a
push to a collection (or to anything aliasing it) clears that collection's type.

### Analysis and refresh

- Completion, hover and definition share one cached analysis of the most recently
  requested source. Each request reloads imports and open buffers and compares the whole
  source first, so edits to the document, unsaved edits to imports, and disk changes all
  invalidate it. A failed compile never returns a cached result.
- So that short factory and wrapper chains resolve even when the callees are declared
  later, completion, hover, definition and references refine inferred returns with extra
  compiler passes, until they stop changing or after eight passes. Recursive graphs and
  very long chains can stay unresolved. Running programs, diagnostics and symbol indexing
  use the ordinary two-pass compile.

## Completion

`textDocument/completion` (`lsp/completion.c`) offers:

- every top-level function, class, module and interface in the compiled program,
  including the prelude and required files;
- every local and parameter in scope at the cursor. The compiler records the byte range
  each local is valid for. Function bodies and `rescue` clauses open scopes; `if`, `while`,
  `unless` and `until` don't (as in Ruby). A nested `def` sees its enclosing function's
  locals, since the outer range covers it;
- after `receiver.`, the methods of the receiver's class and its superclasses, through the
  receiver resolution above, plus the intrinsic `new` on a class that isn't sealed
  (`initialize` is left out: it runs through `new`). A local assigned once from a class
  name (`kind = Point`) completes as that class;
- after a module name (`Math.`, `JSON.`, a module of your own), its module methods;
- after a built-in namespace (`Time.`, `File.`, `Process.`, ...), its class methods. The
  list lives in `BUILTIN_STATICS` (`lsp/receiver.c`); `tests/lsp_test.sh` checks it
  against the `### `Name.method(...)`` headings in `docs/api/`, both ways;
- after a native object (`Time`, `Channel`, `File`, `Socket`, ...), the VM's own method
  list for that kind plus the methods every native object answers. The receiver can be a
  parameter annotated with the type, a local assigned once from a built-in constructor
  (`started = Time.now()`), or such a call itself (`Time.now().`);
- after a built-in value (a String, Int or Float literal, an Array or Hash literal, or a
  local or parameter known to be `String`, `Array`, `Hash`, `Int` or `Float`), that type's
  native methods and prelude extensions, without duplicates, with `?` on methods that
  return `Bool`.

The receiver may also be a call with a known result type: a native method that always
returns one type (`name.strip().`, `value.to_s().`, `text.split(" ").`), or a prelude or
top-level function with a declared return type. Element types of built-in collections
(`items[0].`) and methods whose result type varies aren't resolved.

Top-level prelude functions that are really methods of a built-in value (`array_map`,
`integer_times`) or internal helpers (`diamond_*`) are left out of the bare-name list;
your own functions are offered whatever their names.

The text being typed rarely compiles: `receiver.` is a syntax error, `receiver.na` an
undefined method, `puts(na` an unclosed call. When the document fails to compile,
completion analyzes a repaired copy, trying in turn:

1. the member access (`.` or `&.` and the partial name) blanked with spaces, or a bare
   partial name replaced with `nil`;
2. the same, with every `(`, `[` and `{` still open at the cursor closed;
3. a plain receiver name (`Math`, which is no expression on its own) blanked as well;
4. the whole statement being typed blanked, for the last line of a function with a
   declared return type.

Only text from the cursor on moves, and completion reads nothing past the cursor, so
receivers still resolve against the original text.

It doesn't filter by what's already typed (clients do that) or offer keywords, so it needs
no trigger characters. `tests/lsp_test.sh` calls every offered built-in name on a real
value, so offering a name the VM doesn't implement fails CI.

## Workspace symbols

`workspace/symbol` (`lsp/workspace_symbol.c`) walks the workspace root, skipping dotfiles
and dot-directories such as `.git`, and compiles every `*.d6` file, preferring an open
file's buffer to the disk. It returns each top-level function, class, module and interface
declared in those files whose name contains the query, ignoring case, with structs and type
aliases as in document symbols.

- A file that fails to compile is skipped without hiding the others.
- Nothing is cached between requests. Editors send this on an explicit "go to symbol in
  workspace" action, not on each keystroke, so walking and compiling each time is accepted.

## References

`textDocument/references` (`lsp/references.c`) finds every use in the workspace of the
top-level function, class, module or interface name under the cursor. It walks the
workspace like `workspace/symbol` and looks for the name where it can only mean that
declaration:

- before `(` or `.` (a call or access);
- after `:`, `|` or `<` (a type);
- after `class`, `module` or `interface` (a declaration).

A candidate is dropped where a local of the same name is in scope, which rules out
keyword-argument labels, Hash keys and shadowing locals. Explicit receiver calls and method
or nested-function declarations aren't part of the scan. With the cursor on one of those,
or on a shadowing local, it returns no global references even if a reachable global shares
the name.

It is name-based, not alias-aware: a bare name in none of those positions (a class passed
as a value, say) isn't found. Results are deduplicated by file and position, since a shared
required file is found once per file that requires it. It returns `null` off such a name or
when the document doesn't compile.

## Rename

`textDocument/rename` runs the same scan and returns a `WorkspaceEdit`
(`{"changes": {uri: TextEdit[], ...}}`) replacing every occurrence with `newName`.

- `newName` must be exactly one identifier: a keyword, an empty string, `A::B`, or
  anything with whitespace returns `null`, since the edit couldn't compile.
- There is no check for a clash with an existing symbol of that name.
- Case isn't enforced: a class may be renamed to a lowercase name, as it may be declared
  with one.
- There is no `textDocument/prepareRename`. A client calls `rename` anyway, and gets `null`
  where the position can't be renamed.

## Formatting

`textDocument/formatting` (`lsp/formatting.c`) normalizes whitespace from the token stream:

- each line is indented by two spaces per nesting level;
- trailing whitespace is trimmed;
- spaces are added around commas and some operators (below);
- a run of two or more blank lines outside a string becomes one.

It isn't a full pretty-printer: the compiler keeps no syntax tree, and a structural
formatter would need a separate parser kept in step with the grammar.

### Nesting

These open a level:

- `def`, `class`, `module`, `interface`, `struct`, `begin`, `case`, `loop` and `do` blocks;
- block-form `if`, `unless`, `while` and `until`, but not postfix modifiers
  (`return 1 if n <= 1`). The keyword is block-form when it starts its line or follows
  something other than the end of a value, such as `=`, an open bracket or a comma;
- open brackets.

Special cases:

- `else`, `elsif`, `when`, `rescue`, `ensure` and a line's leading closers dedent that line
  only.
- An endless `def name(...) -> Type = expr` (or `closure`) opens nothing.
- The optional `do` after `loop`, `while` or `until` belongs to the same level.
- A `def` signature with no body is allowed inside an `interface`.
- `value.class()` is a method call, not a `class` opening a level.

### Token spacing

Between two tokens on one line:

- a comma gets no space before and one after, unless a closing bracket follows;
- assignment, compound assignment, comparison (`==`, `!=`, `<=`, `>=`, `<=>`) and logical
  (`&&`, `||`) operators get a space on each side where they have none.

So `x=1` becomes `x = 1`, and `f(a,b)` becomes `f(a, b)`.

- Existing runs of spaces are kept, so aligned columns stay aligned.
- Arithmetic operators, block bars, unions and ranges are left alone, because the same
  token has a unary or unspaced form elsewhere.
- Operators used as method names (`def ==(other)`, `a.==(b)`) and setter headers
  (`def value=(v)`, `def []=(k, v)`) are left alone.
- Only whitespace between tokens changes, never a string, comment or identifier.

`textDocument/rangeFormatting` returns the edits that start on the requested lines.
Nesting still comes from the whole document, so a range inside a block indents correctly.
A range that ends at column 0 of a line doesn't include that line.

### Formatting limits and tests

- Lines that start inside a multi-line string, or whose line break falls inside one, are
  string content and are never re-indented or trimmed.
- It returns no edits (`null`) when the source has a lexer error, or when the nesting
  doesn't balance to zero at the end: a shape it doesn't model should mean no edits, not
  wrong ones.
- There is no on-type formatting, line reflowing or reordering. `lsp/formatting.h` has the
  full contract.

`tests/formatting_test.c` checks the rules, and over every `.d6` file in the tests,
examples, packages and `lib` (3,600+ files) checks that the token stream doesn't change
apart from line breaks, and that a second pass proposes nothing.

## `.div` templates (diagnostics only)

A document whose path ends in `.div` (see [`packages/div`](../packages/div/README.md) for
the tag grammar) isn't d6 source, so `lsp/div.c` first translates it to d6. The
translation is a C copy of `Div.compile_source` in `packages/div/lib/div/compiler.d6`,
kept in step by hand. The result is compiled without bundling `require`s (a template has
none).

- Each generated line records the template line and column it came from, and diagnostics
  map back through that table. Generated helper code with no single source position
  reports at the template's start.
- A tag body spanning several lines maps each line separately, since it is copied
  verbatim.

Limits:

- **Only diagnostics.** Hover, definition, symbols, completion and workspace search treat
  a template as plain source and mostly find nothing. Supporting expressions inside tags
  would need the same position mapping in each handler.
- **Each template compiles alone.** A call to another template's function (a partial such
  as `<%== author_books_table_html(books) %>`) reports "undefined function", although the
  compiled templates work when an app requires them together. The position is still
  right. Fixing it would mean knowing which templates are loaded together, and a template
  has no `require` line to learn that from.

Clients must send `.div` documents to the server. The VS Code extension gives `.div` and
`.html.div` files the `diamond-template` language id and sends their open, change and
close events. It doesn't apply d6's TextMate grammar to the surrounding HTML, and its other
providers are registered only for `.d6` documents.

## Tests

`make test-lsp` builds the server and runs:

- the receiver, JSON, position and formatting unit tests, and the analysis-cache test;
- `tests/lsp_test.sh`, which drives the real binary over stdio with a bash `coproc`
  through the whole lifecycle (`initialize`, `didOpen`, `didChange`, `didClose`,
  `shutdown`, `exit`), covering hover, definition and document symbols at declarations,
  call sites and across `require`, documents that don't compile, unknown methods, and
  exiting without `shutdown`;
- `tests/v3_editor_test.sh`, a self-contained copy of SkindicateV3's imported schema,
  inherited readers and forward-wrapper queries. It checks that completion, hover and
  definition share one analysis, and stay fresh after unsaved transitive import edits,
  broken imports, closing an import, and disk edits. It needs no other checkout, installed
  cuts or database;
- `tests/lsp_imported_generics_test.sh`, for generic receivers across real imports over stdio, including an unsaved transitive dependency.

## Out of scope so far

- **Receivers beyond the forms above.** An unannotated, dynamic result falls back to
  name-based behavior rather than a guess, and unions the compiler can't represent
  (unknown paths, conflicting parameterized forms) stay unresolved.
- **Methods in workspace symbols,** and anything needing scope resolution beyond one
  compiled program's function, class and local tables.
- **Incremental sync.** Every compile is a fresh compile of the whole bundle, so
  incremental edits would add bookkeeping with no benefit.
- **Transports other than stdio.** Every mainstream editor launches language servers over
  stdio.

Each is a separate possible next step; see `docs/roadmap.md`.
