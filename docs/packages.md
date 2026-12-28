# Cuts

d6's packages are called **cuts**. A project lists them in its `Cutfile`, `facet` installs
them into `cuts/`, and code loads one with `require_cut "name"`.

- `facet` is a separate program (`build/facet`, built from `tools/facet*.c`), not part of
  the `d6` runtime, the way RubyGems' `gem` is separate from `ruby`.
- The public registry is [cuts.rolld6.codes](https://cuts.rolld6.codes), and it is facet's
  default.
- `.d6` is the source extension for new cuts. Older `.di` sources still load, and facet
  accepts both, so immutable releases stay installable.

For the publishable package contract and the registry's design history, see
[cut-contract.md](cut-contract.md) and [package-registry-plan.md](package-registry-plan.md).
This page covers what is implemented today.

## Quick start

```sh
facet new cli myapp   # a new project, with its Cutfile
cd myapp
facet add csv         # adds the newest csv release as "^x.y.z"
facet install         # fetches it into cuts/csv/ and writes Cutfile.lock
```

In a directory you already have, `facet init` writes the `Cutfile` instead of `facet new`.

```ruby
require_cut "csv"
```

## `require_cut "name"`

```ruby
require_cut "greeter"
greet("world")
```

`require_cut` looks for the cut in the project, not next to the requiring file, because
cuts belong to the project:

1. When the requiring file is itself inside an installed cut (`PREFIX/cuts/NAME/...`), the
   `PREFIX/cuts/` it sits in, where facet put that cut's own dependencies beside it. So
   `tools/cuts/deploy/bin/deploy` works from the repository root, not only from `tools/`.
2. The `cuts/` of the entry file's project: the nearest directory above the entry file that
   holds a `Cutfile`. So `d6 ~/tools/report/main.d6` works from anywhere once
   `facet install` has run in `~/tools/report`.
3. `cuts/name/lib/name.d6` under the working directory, last: for `-e`, for a script with
   no project, and for one whose project lacks the cut (a cut's tests run from a scratch
   project that installed its dependencies). It can only add a cut the first two don't
   have, never replace one, so running a tool from inside a downloaded directory cannot
   swap its dependencies for that directory's.

In each place it also accepts the flat `cuts/name/name.d6` layout and the legacy `.di`
paths. When nothing matches, it fails with a "cannot require_cut" error.

`name` must be a bare cut name. One containing `/` (`require_cut "sub/greeter"`) is
rejected before any lookup; there is no path form.

### `require` and `require_cut` never compete

`require "name"` resolves `name` relative to the requiring file (or as an absolute path),
with no fallback. It never looks in `cuts/`, even for a bare name, and `require_cut` never
looks anywhere else. A file and a cut with the same name can sit side by side without
affecting each other.

This is on purpose. A bare `require "name"` used to try a relative file and then quietly
fall back to a package, which left it unclear whether a line loaded a local file or a
dependency. A separate, explicit `require_cut` removes that question.

## Layout convention

```
cuts/
  greeter/
    Cutfile           # manifest (optional)
    lib/
      greeter.d6       # public entry point, same name as the cut
      helpers.d6        # implementation components
```

The public entry point is `lib/<name>.d6`, and a cut's own code requires its other files
with ordinary relative paths from `lib/`. The flat `<name>.d6` location, with no `lib/`,
still loads for cuts that haven't moved.

### Documenting a cut

Write a `##` comment directly above each public `class`, `module`, `struct` or `def`. The
text is Markdown:

```ruby
## Sends a GET request and returns the response Hash.
def http_get(url: String, options: Hash = {}) -> Hash
```

- A blank line or any other line between the comment and the declaration detaches it.
- Ordinary `#` comments are never read, so internal notes stay out of the reference.

For the cuts in this repository and those listed under [Cuts in other repositories](#cuts-in-other-repositories), the docs site
([All cuts](https://rolld6.codes/docs/cuts/index.html)) shows each cut's README followed by
an API reference built from these comments, listing only what is documented.

## Manifests

```ruby
# cuts/greeter/Cutfile
{"name": "greeter", "version": "0.1.0"}
```

A `Cutfile` is one data-only Hash literal. The loader and `facet` read it without running
any d6 code, so expressions, calls, interpolation, duplicate keys, trailing code, and
`require` are all rejected. It may be pretty-printed across lines, and a trailing comma is
accepted.

The filename is fixed, not named after the cut, because the same file serves as the
manifest at a dependency's repository root and, unchanged, after facet installs it.

| Key | Meaning |
|---|---|
| `name` | Must match the cut's directory exactly. A mismatch fails `require_cut`, which catches a cut copied or renamed by hand. |
| `version` | A String. The loader only checks its type, but facet requires a valid version (no leading `v`) to check, pack or publish a cut, the registry stores it as the release version, and `d6 build` records it in a binary's `--version`. |
| `d6` | The d6 versions the cut works with, as a range: `">=1.4.0"`. |
| `experimental` | `true` when the cut's API may change in any release. The registry marks it, and `facet` notes it on install. |
| `requires` | d6 build features the cut needs, such as `["ffi"]` (every build but `MINIMAL=1` ones). `facet` refuses to install it into a d6 without them. |
| `dependencies` | What `facet` fetches; see below. The loader ignores it. |

A cut with no `Cutfile` loads as if manifests didn't exist.

About the `d6` range:

- `facet` won't install a cut whose range excludes the d6 it came with, and the error names
  both versions.
- A development build counts as the release it leads up to, so 1.4.0-dev installs a cut
  that needs 1.4.0.
- The registry leaves out releases the asking d6 can't use, so an older d6 keeps getting
  the last release that works for it.

### Dependencies

```ruby
# Cutfile, at your project's own root
{"name": "myapp", "version": "0.1.0", "dependencies": {"greeter": {"git": "https://example.com/user/greeter", "tag": "v1.0.0"}}}
```

`dependencies` maps each cut name to a spec Hash, from one of two sources:

- **Registry**: `{"registry": "https://...", "version": "^0.1.0"}`, with exactly one
  version constraint. This is what `facet add` writes.
- **Git**: a `git` URL plus **exactly one** of `tag`, `branch`, `commit` or `version`.

The two kinds can't be mixed in one spec, and a missing or ambiguous source, ref or version
is rejected before anything is fetched.

Declaring a dependency doesn't load it. Code that uses a cut still needs its own
`require_cut "greeter"`; `dependencies` only tells `facet` what to fetch so `require_cut`
can find it.

#### Version constraints

A `version` is a range rather than a pinned ref:

- `^1.2.3`: compatible releases (the left-most non-zero digit stays the same, so `^0.1.0`
  excludes 0.2.x);
- `~1.2.3`: patch releases only;
- `>=1.0.0 <2.0.0`: one or two comparators separated by whitespace;
- `1.2.3`: exactly that version.

For a registry dependency, the versions come from the registry's index. For a git
dependency they come from the repository's tags (`git ls-remote --tags --refs`), counting
only tags that parse as versions, with or without a leading `v`. `src/semver.h` has the
exact grammar.

### Development dependencies

Cuts a project needs only for tests or development go in `Cutfile.dev`,
next to `Cutfile`. Its only key is `dependencies`, in the format above:

```ruby
# Cutfile.dev
{"dependencies": {"checker": {"registry": "https://cuts.rolld6.codes", "version": "^0.1.0"}}}
```

- `facet install` and `facet update` read it only in the project they run in. A
  dependency's own `Cutfile.dev` is never read, so the cuts it tests itself with don't land
  in projects that use it.
- Development dependencies resolve in the same graph as `Cutfile`'s (a cut both reach gets
  one version) and are recorded in the same `Cutfile.lock`. A name may be in only one of
  the two files.
- `Cutfile.dev` is never published: `facet pack` takes only `Cutfile`, `README.md`,
  `LICENSE`, `lib/`, `bin/` and `assets/`. It is a separate file, not a key in `Cutfile`,
  because every released facet rejects unknown keys in a cut archive's `Cutfile`.

## `facet`

### Installing

`facet install` reads the `Cutfile` (and `Cutfile.dev`) in the current directory, resolves
every dependency, including dependencies' own, installs each into `cuts/<name>/`, and
writes `Cutfile.lock`.

- A registry cut is fetched with `curl` as a digest-addressed HTTPS archive and checked
  the same way `facet verify` checks one. Every cut is staged before any installed copy is
  replaced.
- A git cut is cloned with `git`, run directly rather than through a shell, so a URL or
  ref from a manifest can never act as shell syntax. It is moved into place with `.git/`
  removed; the lock, not a live repository, records which commit it is.
- A fetched cut's `Cutfile` must name the key it was fetched as, the same rule
  `require_cut` enforces, so a renamed dependency fails at install time.

### The lockfile

```ruby
# Cutfile.lock
{"greeter": {"source": "git", "git": "https://example.com/user/greeter", "commit": "a1b2c3d..."}}
```

`Cutfile.lock` maps every resolved cut, the whole transitive set, to exactly what was
installed:

- a git entry has `"source": "git"` and the commit (older locks without `source` still
  read);
- a registry entry has `"source": "registry"`, the registry, the version, the archive's
  `sha256`, and its `size`;
- an unknown source type or field is an error.

facet writes it as one line of JSON, which is also a d6 Hash literal, so `JSON.parse` reads
it. It reads a lock back like any manifest, so a pretty-printed one works too.

With a lock that still covers `Cutfile` and `Cutfile.dev`, `facet install` installs exactly
what it records, without consulting any version index or moved tag. It resolves again
only when a direct dependency is missing from the lock, comes from a different source, is
locked outside its constraint, or names a different commit; it says so, and keeps each
locked registry version that still fits. A tag or branch that moved isn't visible in the
lock, which records only the commit.

`facet update` always resolves from scratch: it picks up moved branches, takes every
registry cut to the newest release its constraint allows, and rewrites the lock.
`facet update <name>...` moves only the named cuts, which must already be locked, and keeps
every other locked version that still fits.

### How resolution works

- Registry dependencies resolve from metadata during `facet update`, so the whole graph is
  settled before any archive downloads. For git dependencies, resolving *is* fetching: a
  dependency's own dependencies are in its `Cutfile`, which needs a clone to read.
- When two requesters constrain the same cut with ranges, facet intersects them and picks
  the highest available version that satisfies both. An empty intersection is an error
  naming both requesters and their ranges.
- Two requesters asking for different exact refs (`git` URL, `tag`, `branch`, `commit`)
  of one cut is an error naming both. facet can't pick one, because two versions of a cut
  can't coexist in one program (see [below](#whats-deliberately-out-of-scope-so-far)).
  Mixing an exact ref and a range for one cut is also an error, unless whichever resolved
  first already satisfies the other.
- A cycle (A depends on B depends on A) ends safely: the walk stops at a name it has
  already seen.

A ranged dependency's own dependencies aren't known until one version of it is picked,
and that choice depends on every requester's constraint, some of which may turn up later.
So facet resolves exact refs at once, defers each ranged name until nothing else is left,
then resolves the deferred names one at a time, folding in whatever each uncovers.

Even so, a name can be picked before a requester found later wants a tighter range that
excludes it. Then facet **backtracks**: it throws away its scratch clones and resolves
the whole graph again, carrying every constraint learned so far, so the next attempt picks
correctly the first time it reaches that name. That takes at most one retry per affected
name. A resolver that somehow doesn't converge stops with an internal error rather than
looping. A truly disjoint pair of ranges is still an immediate error, not a reason to
retry. [`tools/facet_resolve.c`](../tools/facet_resolve.c) is the implementation.

### `facet new`

```sh
facet new <kind> <path>
facet new graphql <path> --auth
facet new <kind> <path> -d <adapter>
```

`facet new` creates a project directory at `<path>` with code, tests and a README that
work as generated, once `facet install` has fetched the cuts it names.

- The project name is the path's last component, and it follows the cut-name rules
  (lowercase ASCII letters, digits and underscores, starting with a letter).
- The parent directory must exist, and `<path>` must not.

| Kind | What it creates |
| --- | --- |
| `cli` | A command-line program: `main.d6` passes `ARGV` to the project's `main` and exits with the status it returns. `--version` prints the Cutfile's version, which `File.embed` reads in at compile time. |
| `web` | A web application served by `gremlin`, with `rack` middleware, both runtime dependencies from the registry. |
| `graphql` | A GraphQL API built schema-first with `GraphQL::App` (the `graphql` cut) and served by `gremlin`. `lib/schema.graphql` holds the schema, which `File.embed` compiles in, so it needs d6 1.1.0 or later. The example keeps notes in memory: `POST /graphql` runs a query, `GET /schema.graphql` shows the schema, and errors carry a code in `extensions.code`. |
| `graphql --auth` | The same GraphQL API with accounts, stored in SQLite through `mjolnir`. [`heimdall`](../packages/heimdall/README.md) does the account work:<br>- sign-up, sign-in and sign-out;<br>- password change, reset and email verification, with tokens sent from a mail outbox;<br>- sign-in lockouts and rate limits;<br>- an `@auth(as: ANY \| VERIFIED)` schema directive.<br>Notes belong to an account, and only a verified account can add one. Messages print in the server log until `MAIL_COMMAND` names a sendmail-style command. |
| `tcp` | A line-based TCP server that uses `IO.poll` to serve every client from one thread. |
| `udp` | A UDP server that answers each datagram. |
| `lib` | A library cut ready for `facet check`: a full manifest (version `0.1.0`, MIT `LICENSE`), with the maintainer taken from `git config user.name`/`user.email`, or placeholders when those are unset or unusable. |

`-d <adapter>` (or `--database <adapter>`) adds a database connection to any kind but `lib`.
The adapter is `sqlite3`, `postgresql`, `mysql` or `mariadb`; `sqlite` and `postgres` work too.
The project gains:

- `config/database.json`, the connection settings. A server's password comes from the
  `DATABASE_PASSWORD` environment variable.
- The adapter's cut (`sqlite3`, `postgresql` or `mysql`) and
  [`database_config`](../packages/database_config/README.md) in its `Cutfile`.
- `lib/database.d6`, which loads both. Its `Database.open()` returns the connection. `DATABASE_CONFIG` names
  another settings file.
- `test/database_test.d6`, which checks that the database answers. For a server it is skipped
  while `DATABASE_PASSWORD` is unset.

`graphql --auth` projects keep their accounts in SQLite and list its cut, so they take no other
adapter.

Every kind shares one layout:

```text
<name>/
  Cutfile              the name and version 0.1.0 (which `d6 build` records), plus
                       any dependencies
  Cutfile.dev          minitest, a development dependency
  README.md
  .gitignore
  main.d6                  (not for lib) the entry point
  lib/<name>.d6            the code, in a module or class named after the project
  test/<name>_test.d6      tests for it
  test.sh                  runs every test/*_test.d6
```

The tests load the `minitest` cut with `require_cut "minitest"`. It is listed in
[`Cutfile.dev`](#development-dependencies), so `facet install` fetches it for the project's
own tests, but a `lib` project's users never install it. `test.sh` stops with a reminder
when `cuts/minitest` is missing.

The project's module is the name in CamelCase (`my_app` becomes `MyApp`), so `facet new`
refuses a name whose module would collide with:

- a built-in such as `File`, `Time` or `StandardError`, or minitest's classes;
- for `web` and `graphql`, a dependency cut or one of its classes (such as rack's
  `Router`);
- for `web`, the `Pages` class its template defines;
- with `-d`, `Database` or `DatabaseConfig`;
- for `graphql`, the classes its template defines (`note` would collide with
  `struct Note`) and, with or without `--auth`, `heimdall`, `mjolnir`, `arel` or the
  `--auth` template's classes.

`tests/facet_new_test.sh` builds every kind, runs its tests and entry point, and checks
that the reserved list still matches the compiler and library sources.

### `facet init` and `facet add`

```sh
facet init [name]     # writes a fresh Cutfile; defaults name to the
                       # current directory's own basename if omitted
facet add <name>... [--dev] [--registry <https-url>]
facet add <name> [--dev] [--registry <https-url>] [--version <constraint>]
facet add <name> [--dev] --git <url> (--tag <ref> | --branch <ref> | --commit <ref> | --version <constraint>)
```

`facet init` writes a `Cutfile`, and refuses if one exists.

`facet add` needs a `Cutfile` (from `facet init`, or written by hand):

- Without `--git`, the dependency comes from `--registry`, or the public registry at
  `https://cuts.rolld6.codes`. Without `--version`, it asks the registry for the newest
  release that isn't yanked and writes `^` plus that version, so `facet update` takes
  compatible releases only.
- Several names (`facet add toml csv http`) are added as if by separate commands, with the
  same `--dev` and `--registry`. `--version`, `--git` and the refs describe one cut, so
  they take one name. If a name fails, the ones before it stay added.
- `--dev` writes to `Cutfile.dev`, creating it if needed. The name must not already be in
  either file.
- A name that is already present is an error: edit or remove the existing entry by hand.
- It checks what it writes the way `facet install` would: exactly one of `--tag`,
  `--branch`, `--commit` or `--version` for a git dependency, and a `--version` that
  parses as a constraint.

`facet add` rewrites the **whole** `Cutfile` from its parsed form, so comments and unusual
formatting don't survive; the new file is pretty-printed. Every existing dependency keeps
its exact kind (a `branch` dependency stays a `branch`), because getting that wrong would
silently change what a dependency tracks.

### Checking, packing and publishing

- `facet check <cut-directory> [--files]` validates a cut's publishable layout, manifest
  and file inventory, without installing dependencies or building an archive. `--files`
  prints the sorted list of files that would be packed.
- `facet pack <cut-directory> <output.tar>` packs exactly that list as a deterministic
  ustar archive and prints its SHA-256.
- `facet verify <archive.tar> [--sha256 <digest>]` checks a packed archive without
  extracting it. Pass the expected digest when checking bytes against a trusted lockfile
  or registry record.
- `facet publish <cut-directory> --registry <https-url> --token <token>` runs the same
  checks, then sends the verified archive to the registry. The token is used for that
  request only and is not stored in the project.

[cut-contract.md](cut-contract.md) describes what these check. A git dependency's whole
repository becomes the installed cut; there is no way to name a subdirectory of a larger
repository as the cut root.

In a checkout of this repository, `tools/install_local_cuts.sh <project-directory>`
installs every bundled cut from `packages/` into that project's `cuts/` as verified
archives, with no registry and no lockfile.

## Packages in this repository

Each lives in `packages/NAME` with its own `Cutfile`, README and tests, and installs with
`facet` like any other cut. The published ones each have a page under
[All cuts](https://rolld6.codes/docs/cuts/index.html). Six were taken down and are not
published: `active_auth`, `active_discussion`, `active_karma`, `active_social`,
`active_tagging` and `dials`.

| Package | What it is |
| --- | --- |
| `accounts` | Sign-in pages, a session and a GraphQL client in React to copy into a web app on `heimdall` |
| `active_auth` | Account, session, password reset, and recovery-code models (not published) |
| `active_discussion` | Threaded comments, karma votes, and moderation signals (not published) |
| `active_karma` | Project trust signals into persona state (not published) |
| `active_record` | SQL repositories, models, validation, and migrations |
| `active_social` | Follower relationships backed by ActiveRecord (not published) |
| `active_tagging` | Normalized tags and tagging relationships (not published) |
| `app_scripts` | Scripts to copy into an app: run its local stack, run its tests, generate GraphQL types |
| `arel` | Immutable SQL builder with dialect visitors and a [prepared statement cache](databases.md#reusable-postgresql-and-mysql-statements) |
| `blobs` | Content-addressed file storage for uploads: atomic writes, deduplication, type sniffing and a grace-period sweep |
| `calls` | Voice and video calls: WebRTC signaling over WebSocket for rooms the app chooses, across gremlin workers |
| `cancellation` | Cooperative cancellation tokens, deadlines, and task scopes |
| `cookies` | Cookie parsing, signing, encryption, and session helpers |
| `csv` | Read and write CSV, including files too large to load at once |
| `database_config` | Load JSON database configuration and open a connection |
| `deploy` | Ship a web app to a Linux host from one `deploy.toml`: health-checked releases with rollback, backups, nginx and certbot |
| `dials` | HTTP routing and controller responses (not published) |
| `div` | Compile view templates into d6 source |
| `ffi` | Call functions in C libraries |
| `graphql` | GraphQL schema, query execution, and a `POST /graphql` endpoint |
| `graphql_server` | The server around a GraphQL API with accounts: routes, sign-in, rate limits, a request log and OpenTelemetry |
| `graphsql` | GraphQL-aware SQL selection and association preloading |
| `gremlin` | Concurrent fiber-based HTTP server with [keep-alive and timing events](networking.md#gremlin-http-and-timing) |
| `http` | HTTP server and client with reusable sessions and [custom transports](networking.md#http-and-websocket-client-transports) |
| `gtk4` | Native GTK 4 forms on Linux, through FFI |
| `heimdall` | Accounts for GraphQL apps on mjolnir: passwords, sessions, reset and verify tokens, rate limits, a mail outbox and `@auth` |
| `html` | Parse HTML into a tree and query it with CSS selectors |
| `jobs` | Durable database-backed background jobs |
| `live` | Change notices over WebSocket: a page subscribes to a scope with its token and hears when it changes, across gremlin workers |
| `log_viewer` | Format structured JSON log streams |
| `logger` | Leveled text and structured JSON logging |
| `markdown` | Render Markdown to HTML, with heading ids and a table of contents |
| `minitest` | Assertions, skips, setup/teardown hooks and a test runner (a copy of `lib/minitest.d6`); `facet new` projects list it in `Cutfile.dev` |
| `mjolnir` | Stateless data mapper on Arel: schemas, immutable queries, changesets, a Repo, and migrations |
| `multipart` | Parse multipart form data and file uploads |
| `mustache` | Mustache templates rendered at run time |
| `mysql` | MySQL and MariaDB over a socket, without a client library |
| `network_safety` | Guard outbound HTTP URLs against local names and private IPv4 literals |
| `opentelemetry` | Send metrics and traces to New Relic, Datadog, Grafana or any other OpenTelemetry service |
| `postgresql` | PostgreSQL over a socket, without libpq |
| `presence` | Combine session heartbeats into online status with SQLite |
| `rack` | Compose HTTP request middleware |
| `redis` | Redis client using RESP2 and RESP3 |
| `registry` | Cut registry storage primitives |
| `resend` | Email through the Resend HTTPS API, as a heimdall mailer or a sendmail command |
| `sqlite3` | SQLite, through FFI and the system's library |
| `stealth` | A coming-soon page in front of an unreleased app, with beta keys and invite requests |
| `terminal` | Keys, text widths and redraws for full-screen terminal programs |
| `toml` | Read and write TOML 1.0 configuration files |
| `ui` | React components and a stylesheet to copy into a web app, themed by CSS variables |
| `websocket` | WebSocket handshake and framing with [custom client transports](networking.md#http-and-websocket-client-transports) |
| `window` | Desktop windows showing a web page that can call d6 functions (needs the `d6-window` helper, Linux for now) |

## Cuts in other repositories

A cut doesn't have to live here to be published or documented.
`applications/registry/external-cuts.json` lists other repositories, each pinned to the
commit their cuts were last published from. The docs site and `make test-docs` read
those cuts from checkouts that `tools/fetch_external_cuts.sh` makes. Their dependencies on
cuts from this repository are checked against this repository's inventory (see
[the registry release plan](registry-release-plan.md#cuts-in-other-repositories)).

| Repository | Cuts |
| --- | --- |
| [legbracelet](https://github.com/diamond-language/legbracelet) | `terminal_paint` (colors, borders, layout, tables, lists and trees), `terminal_widgets` (text input and area, list, table, file picker, viewport, spinner, progress, timers), `terminal_forms` (forms and prompts), `terminal_markdown` (Markdown drawn for the terminal), `terminal_program` (programs as a model, update and view), `terminal_motion` (springs for animations), `terminal_log` (colorful logs), `terminal_cli` (commands, flags and styled help) and `terminal_ssh` (terminal programs over SSH), ports of Charm's Lip Gloss, Bubbles, Huh, Glamour, Bubble Tea, Harmonica, Log, Fang and Wish |

## What's deliberately out of scope so far

- **Two versions of one cut in a program.** This is a constraint, not just unbuilt work:
  d6 compiles every `require`d and `require_cut` file into one flat namespace with shared
  global tables (`DIAMOND_MAX_FUNCTIONS`, `DIAMOND_MAX_CLASSES` and `DIAMOND_MAX_MODULES`
  in `src/vm.h`), so the same function and class names would collide. That is why
  conflicting exact refs are an error, while two ranges can still meet on one version.
- **Search and install by name.** There is no `facet search`, and `facet install` takes no
  cut name: add a dependency with `facet add NAME`, which uses the public registry by
  default, then run `facet install`.

Each of these is a plausible next slice, sized independently rather than attempted
together.
