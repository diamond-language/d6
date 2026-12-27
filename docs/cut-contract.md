# Publishable cut contract

What a cut must look like to be published, and what facet and the registry guarantee about
it. Day-to-day use is in [packages.md](packages.md), and the wire API in
[registry-protocol.md](registry-protocol.md). The public registry runs at
`https://cuts.rolld6.codes`.

New cuts use `.d6` sources. facet still accepts and audits `.di` sources in existing
releases, which are immutable; the layout below is for new cuts.

## Identity and layout

A cut has one canonical, case-sensitive name and one public entry point. Names:

- use lowercase ASCII letters, digits and underscores, start with a letter, and are at most
  63 bytes;
- can't differ from another only by case, or contain path separators, dots, percent
  encoding or Unicode lookalikes.

So a name is also an unambiguous path on a case-insensitive filesystem. Scoped names would
need a namespace scheme designed first.

A cut's source lives at `packages/<name>/` in d6's repository, or at the root of its own
repository. Either way, the root looks like this:

```text
<cut root>/
  Cutfile             required
  README.md           required
  LICENSE             required
  lib/
    <name>.d6         required: the public entry point
    <name>/...        optional implementation files
  bin/                optional
  assets/             optional
  test.sh             development only
  tests/              development only
```

An installed cut lives at `cuts/<name>/` in the project that uses it, with
`cuts/<name>/lib/<name>.d6` as its entry point. Installing never writes into d6's own
`packages/` tree. One version of each name is chosen for the whole application, because
the compiler has a single flat namespace.

## Manifest

The `Cutfile` is **data**: one Hash literal with String keys, and String, Hash, Array,
Boolean or integer values. No calls, interpolation, variables, `require` or other
expressions. Duplicate keys and unknown top-level keys fail, and the file can be at most
1 MiB. The registry reads it and never executes it, and facet parses the same bytes with
the same rules before publishing.

```ruby
{
  "name": "greeter",
  "version": "1.2.0",
  "summary": "Small greeting helpers",
  "license": "MIT",
  "maintainers": [{"name": "Ada Lovelace", "contact": "ada@example.com"}],
  "dependencies": {"logger": "^0.4.0"}
}
```

| Key | Rule |
|---|---|
| `name` | Matches the root directory and the entry point. |
| `version` | Strict SemVer 2.0.0, without a leading `v`. Build metadata isn't accepted yet. |
| `summary` | Single-line plain text, 1–160 bytes. |
| `license` | Nonempty. Meant to be an SPDX expression, but facet doesn't check SPDX yet. |
| `maintainers` | 1–8 Hashes, each with exactly a `name` and a distinct `contact` (below). |
| `dependencies` | Optional. Cut name to version range: runtime dependencies only. |
| `d6` | Optional. The range of d6 versions the cut works with (below). |
| `experimental` | Optional. `true` when the cut's API may change in any release (below). |
| `requires` | Optional. d6 build features the cut needs, such as `["ffi"]` (below). |

### Maintainers

Each entry has a `name` (1–80 bytes of printable UTF-8, no leading or trailing spaces) and
a `contact` (an email address, or an `https://` URL without credentials, at most 200
bytes).

- **This is public**: the registry catalog shows it. Use an address or issue tracker you
  mean to publish.
- It is for display only. Ownership and publishing rights come from operator-issued
  credentials, not from this list.

`facet check`, `facet pack` and `facet publish` require `maintainers`. Archives published
before the field existed still verify and install (`facet verify --json` reports
`"maintainers": []` for them). To add maintainers to a published cut, publish a new
version: existing releases are never rewritten.

### Dependencies

- A range is the only allowed form in a published cut. No Git branches, URLs or local paths.
- Declaring a dependency doesn't load it: a cut must `require_cut` every cut it uses. The
  publisher rejects undeclared imports where it can see them.
- Ranges should cover the versions actually tested, without pinning to a single release.
  The application's `Cutfile.lock` records the exact versions; a published cut's own
  lockfile is ignored.
- Development dependencies belong in the project's `Cutfile.dev`, never in the published
  graph.
- Optional homepage, source, documentation and issue links are display metadata, and
  never decide where facet fetches bytes from.

### The `d6` range

`"d6": ">=1.4.0"` uses the same syntax as a dependency range.

- facet refuses to install a cut whose range excludes the running d6, naming both.
- A prerelease d6 counts as the release it leads up to: 1.4.0-dev as 1.4.0.
- Leave it out only when the cut works with every d6 release, 2.0 and later included.

facet before 1.4.0 rejects a manifest with a `d6` key. Those versions also send no `?d6=`
on metadata requests, so the registry hides releases that have a range from them, and they
keep resolving to the last release without one.

### `experimental` and `requires`

`"experimental": true` says the cut's API may change in any release, patch releases
included. The registry catalog marks such a cut, and facet prints a note when it installs
one. Leave it out, or set it to `false`, for a cut that follows SemVer.

`"requires": ["ffi"]` lists d6 build features the cut can't work without. The only one so
far is `ffi`: a d6 that can call C libraries. `MINIMAL=1` builds can't. The static tarball and the
browser build have it for SQLite alone, and
d6 2.x needs `make FFI=1`.

- facet refuses to install a cut that requires a feature its d6 lacks, and says how to get
  it. It checks the registry's release record before downloading, and the cut's own
  `Cutfile` before installing from any source, `Cutfile.lock` included.
- `facet check`, `facet pack` and `facet publish` reject a feature they don't know, and
  one named twice.

facet before 2.5.0 rejects a manifest with either key, so a cut with them should also say
`"d6": ">=2.5.0"`. The registry then hides it from older facets.

Releases published before the rename contain `diamond.cut` instead of `Cutfile`, and tools
still read them. A directory or archive with both is rejected.

There is no field yet for external system libraries.

## Checking and packing

### `facet check <cut-directory>`

The local preflight before publishing. It checks:

- the name, directory and strict version;
- the summary, license, maintainers, dependency ranges, `experimental` and `requires`, and rejects unknown keys;
- that `Cutfile`, `README.md`, `LICENSE` and `lib/<name>.d6` exist as regular files;
- the files that would be published (`--files` lists them);
- literal imports: a path that escapes the cut, or a `require_cut` of a cut the manifest
  doesn't declare. Dynamic imports can't be checked.

Passing is required for publishing but doesn't publish anything.

### What gets published

`Cutfile`, `README.md`, `LICENSE`, and the regular files under `lib/`, `bin/` and
`assets/`. Everything else (tests, VCS files, lockfiles, build output, installed `cuts/`)
is left out.

Inside those directories, any of these fails the check: a hidden, credential-like or cache
file; a symlink, hardlink or special file; a non-ASCII or case-colliding name. Limits:

| Limit | Value |
|---|---|
| One file | 10 MiB |
| All files | 50 MiB |
| Number of files | 4,096 |
| Path length | 99 bytes |

### `facet pack <cut-directory> <output.tar>`

Writes a deterministic, uncompressed [ustar archive](https://www.gnu.org/software/tar/manual/tar.pdf)
of exactly the checked files, and prints the list and the SHA-256 digest.

- The output must be outside the cut directory and must not exist yet.
- Entries are regular files only, sorted by path, followed by two zero blocks.
- Every entry has uid and gid 0, empty owner and group names, and mtime 0. Its mode is
  0755 if the source has any execute bit, otherwise 0644.

So the same contents always produce the same archive bytes.

### `facet verify <archive.tar> [--sha256 <digest>]`

Checks an archive without extracting it or running its code:

- rejects unsafe paths, noncanonical headers, unexpected bytes, missing required files and
  invalid metadata;
- runs the same import check as `facet check`;
- reports the cut's name, version and SHA-256.

With `--sha256`, the archive must match that digest. Use that form to confirm an archive
matches a lockfile or registry record; a plain `verify` only inspects it.

`--json` prints one JSON object on success, with the protocol, name, version, SHA-256,
size, maintainers and dependency ranges, `"experimental": true` and `requires` when the cut
sets them, and nothing for an invalid archive. The registry
publisher reads this output.

## Release and install guarantees

- **Immutable.** A registry, name and version identify exactly one archive and manifest.
  A failed or yanked release can't be republished with different bytes.
- **Verified before extraction.** facet checks the digest from the lockfile before
  extracting. Extraction rejects absolute paths, `..`, escaping symlinks and hardlinks,
  device files, duplicate entries and case-folding collisions.
- **No code runs while installing.** Resolution uses registry metadata only, and there are
  no lifecycle scripts. A cut's code runs only when the application loads it.
- **Yanked releases.** New resolution skips them, but a locked, verified release stays
  installable. Only a security or legal takedown removes one, and that gives an explicit
  error, never a silent substitute.
- **Ownership.** Publishing needs ownership of the name and an authenticated credential.
  Owner changes and releases are audited. A bad release is deprecated or yanked, not
  deleted.
- **One source per name.** The client pins each name's registry. If two dependents ask for
  different sources or incompatible ranges, resolution fails and shows both paths through
  the graph, rather than falling back to another registry.

## Sources facet understands

- **Registry:** `{"registry": HTTPS_URL, "version": RANGE}`. Versions and transitive
  dependencies come from the registry's version 1 metadata API.
- **Git:** `{"git": URL, "version": RANGE}` (or a tag, branch or commit). Versions come from
  tags. Lock entries record `"source": "git"`; older entries without a source still read,
  and an unknown source type fails.

`facet install` installs exactly what `Cutfile.lock` records, and `facet update` resolves
again from registry metadata. Neither executes metadata. A cut installed by hand as a flat
`cuts/<name>/` directory still loads; published cuts use `lib/`.

Versions in this repository aren't necessarily published. Ask the registry what's
available.

## Publishing access

For the public registry, [request maintainership through GitHub issues](registry-maintainership.md).
That guide covers the evidence needed, the operator review and how the credential is
delivered. Publishing needs approval first.
