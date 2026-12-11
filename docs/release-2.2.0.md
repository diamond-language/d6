# d6 2.2.0

2.2.0 brings the language server and the VS Code extension up to date with the
language, and fixes what the Bitter, sluice and ballot example apps ran into. Nothing
in it is **Breaking** under the [compatibility policy](compatibility.md).

## Editors

- **Completion works while you type.** Completion used to need a document that
  compiled, so it went quiet the moment you typed `receiver.`. It now works on a repaired
  copy of the text when the document doesn't compile, so these all complete:
  - a dot with nothing after it;
  - a partial name;
  - an unclosed call (`puts(name.`);
  - the last line of a function with a declared return type.
- **More receivers complete:**
  - module methods (`Math.`, `JSON.`, your own modules);
  - built-in class methods (`Time.`, `File.`, `Process.`);
  - native objects such as a `Time`, `Channel`, `File` or socket, whether annotated,
    assigned once from a built-in constructor (`started = Time.now()`), or the call itself;
  - a local holding a class (`kind = Point`).
- **Less noise:** completion no longer offers `initialize` or the prelude's internal
  helpers (`integer_times`, `array_sort`).
- **Hover shows more:**
  - inferred locals: `count = 1` is `Int`;
  - native objects (`Time`) and class-value locals (`Class`);
  - a type alias's declaration;
  - `struct Point` and `sealed class Shape`.
- **Shadowing fix:** a local named like a prelude function (`e`) is shown as the local.
- **Type aliases** get go-to-definition, and the outline and workspace symbols list them.
  Structs are listed as structs.
- **VS Code extension 0.9.0:**
  - highlighting for `case`, `when`, `struct`, `sealed`, `protected`, `delegate`,
    `closure`, `__FILE__` and `__DIR__`, and the built-in `Class`, `Range`, `Time`,
    `Channel`, `Tensor` and `Supervisor` types;
  - a new line indents after a block opener, and `end`, `else`, `elsif`, `when`, `rescue`
    and `ensure` move back out.

[The language server](lsp.md) describes each of these.

## Fixes

- `while cond do` and `until cond do`: a `do` ending the header line opens the loop.
  Before, a condition ending in a call (`while items.any?() do`) took the `do` as that
  call's block. Inside `begin`, such a loop also keeps `nil` narrowing for the locals it
  uses.
- Calling a method that a built-in class value doesn't answer (`Socket.gethostname()`)
  now says what such a value does answer. Before, the error suggested the very call that
  had failed.

## Cut releases

These have been published to the registry since 2.1.0. Each needs no newer d6 than its
Cutfile says. Run `facet update NAME` in a project to move to one:

- **deploy 0.5.0**: `[binary]` ships a backend as standalone `d6 build` programs, so the
  host needs no d6 and the release carries no sources.
  - `deploy build` compiles each program in a container of the host's distribution, from
    the d6 release's `.deb`, checked against `SHA256SUMS`.
  - `deploy run` runs a program in such a release (`deploy run bin/backup`).
- **mjolnir 0.7.0**: `Repo#upsert(changeset, conflict, update = nil)` inserts a row, or
  updates the one with the same `conflict` columns, in one statement. It works on SQLite,
  PostgreSQL, MySQL and MariaDB. heimdall 0.1.6 and registry 0.3.9 accept it.
- **redis 0.4.0**: `watch(keys)` and `unwatch()`, for read-decide-write retries. If
  another client changed a watched key, `multi` returns `nil` and runs nothing.
- **live 0.2.0**: `Live::Revisions` works on MySQL and MariaDB as well as SQLite and
  PostgreSQL.
- **rack 0.4.0** and **div 0.4.0**: text responses say `charset=utf-8`, so browsers never
  guess a legacy encoding.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v2.2.0).
The extension is `rolld6.d6` on the Visual Studio Marketplace.
