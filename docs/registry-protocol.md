# Cut registry protocol, version 1

The wire contract between facet and a cut registry: metadata, authentication, archives,
publishing and administration. The public registry at `https://cuts.rolld6.codes` implements
it. Git dependencies don't use it. What a publishable cut contains is in
[cut-contract.md](cut-contract.md).

## Identity

A release is identified by `(registry URL, cut name, version)`, and each one is immutable,
metadata and archive digest included.

- **Registry URL:** a normalized HTTPS origin plus an optional base path, with no query or
  fragment. facet stores the exact configured URL in the lockfile and never substitutes
  another registry.
- **Name:** follows the cut name rule in [cut-contract.md](cut-contract.md#identity-and-layout).
- **Version:** canonical SemVer 2.0.0, without a leading `v` or build metadata.

## Responses

- Every response includes `"protocol": 1`. An unknown protocol version fails.
- Responses are UTF-8 JSON with bounded sizes and unique object keys.
- Clients ignore unknown fields only where they're optional display fields. An unknown field
  in an identity, dependency or artifact record fails.
- Metadata is data: neither resolution nor installation runs a cut's code.

### Errors

A failed request returns a JSON object with `Content-Type: application/json`:

```json
{
  "protocol": 1,
  "error": "release_exists",
  "message": "version 1.2.0 is already published",
  "request_id": "01J..."
}
```

`error` is a stable code for programs; `message` is for people and isn't parsed.
`request_id` is optional for local clients, and hosted deployments include it for support.

| Status | Code | Meaning |
| --- | --- | --- |
| 400 | `invalid_request` | Malformed path, header or archive request |
| 401 | `unauthorized` | Missing or invalid credential |
| 403 | `forbidden` | Credential lacks the required scope |
| 404 | `not_found` | Cut, release or blob doesn't exist |
| 409 | `release_exists` | Conflicts with an immutable release |
| 409 | `idempotency_conflict` | Idempotency key reused for another body |
| 409 | `last_owner` | Removing the final owner is forbidden |
| 413 | `payload_too_large` | Request exceeds the configured limit |
| 417 | `invalid_request` | Unsupported HTTP expectation |
| 422 | `invalid_archive` | Archive fails cut or manifest validation |
| 429 | `rate_limited` | Wait before retrying |
| 431 | `invalid_request` | Request line or headers too large |
| 500 | `internal_error` | The server couldn't complete a valid request |
| 503 | `unavailable` | Temporarily unavailable |

Clients may retry `429`, `500` and `503` with bounded backoff. They must not retry a publish
after `400`, `401`, `403`, `409` or `422` without changing the request.

## Authentication

Publishing and administration send `Authorization: Bearer <token>` over HTTPS.

| Scope | Allows |
|---|---|
| `publish:<name>` | Publishing a release of one cut |
| `manage:<name>` | Yanking, restoring, and managing owners of one cut |
| `admin` | Takedowns and credential administration |

Reads are public.

- Tokens are random 256-bit secrets with a required expiry. Only their SHA-256 fingerprints
  are stored, and the API never returns them.
- Issuing, rotating and revoking are local operator actions in v1
  (`applications/registry/credentials.d6`). Rotation revokes the old credential atomically
  with issuing its replacement.
- Credentials containing control characters are rejected.
- Audit events record a credential's identity, scopes and expiry, never the token.

## Read API

Paths are relative to the configured registry base, with segments percent-encoded from
validated ASCII names and versions. Responses use `Content-Type: application/json`, and may
use `ETag` and `Cache-Control`. Clients may cache them, but an install from a lockfile never
queries the version index.

### `GET /v1/cuts/<name>/versions`

Returns `"protocol": 1` and a `versions` array, sorted by SemVer precedence and then by
version text. Each record has exactly `version` and `yanked`; the release itself is at the
fixed path below.

- The index may leave out yanked releases, but a direct lookup of a locked release still
  works unless it was taken down.
- Clients treat the order as presentation only and choose deterministically themselves.

#### The `d6` query

facet adds `?d6=<version>` (the d6 it installs for) to this request and to the release
request below.

- The registry lists only releases whose `d6` range includes that version (a prerelease
  counts as its release), and answers 404 for a release that excludes it.
- A request without `?d6=` comes from a facet older than the field, so it sees only releases
  without a range.
- Any other query, or a `d6` value that isn't a version, is a 400.
- A registry older than the field answers the query with an error, so facet retries
  without it. Such a registry has no cut with a range, and facet checks every manifest's
  range anyway.

### `GET /v1/cuts/<name>/versions/<version>`

Returns a release record:

```json
{
  "protocol": 1,
  "name": "greeter",
  "version": "1.2.0",
  "dependencies": {"logger": "^0.4.0"},
  "yanked": false,
  "archive": {
    "path": "/v1/blobs/sha256/0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
    "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
    "size": 12345
  }
}
```

- A release whose manifest has a `d6` range also has `"d6": "<range>"`, and facet checks it
  again before installing.
- The name and version must match the request. Dependencies follow the `Cutfile` rules.
- The archive path stays under the registry base; a redirect to another origin is rejected.
  The digest is 64 lowercase hex characters, and the size is a positive integer within the
  archive limit.
- Display metadata is kept apart from these fields and never supplies a download URL.

### `GET /v1/blobs/sha256/<digest>`

Returns the exact uncompressed tar bytes described in [cut-contract.md](cut-contract.md),
with `Content-Type: application/octet-stream` and a bounded `Content-Length`. A blob is
addressed by its digest and never changes.

Before extracting, facet:

1. hashes the whole response and checks the expected size and digest;
2. runs the archive verifier;
3. checks that the manifest's name, version and dependencies equal the release record.

A missing release or blob is an explicit error: a locked install never picks another
version, registry or digest. Transient errors may be retried a bounded number of times, and
never start a new resolution.

## Resolution

A project dependency names its registry and a SemVer range. Resolution fetches only version
indexes and release records, and picks one version per cut name for the whole program,
satisfying every incoming range.

- Stable versions are preferred. A prerelease is eligible only when a requesting range
  explicitly includes a prerelease of the same base version.
- Yanked versions are excluded. Ties are broken by version text, so results are
  deterministic.
- `facet install` uses an existing lock without consulting the indexes.
- `facet update` resolves again and may change versions, but keeps a locked version that
  still satisfies every constraint unless asked to update that cut.
- A source disagreement, incompatible ranges, missing metadata or an unsatisfiable cycle is
  reported with the paths of the cuts that asked.
- Nothing is downloaded until a complete graph has been chosen.

## Lockfile record

A registry entry:

```ruby
{"greeter": {"source": "registry", "registry": "https://cuts.example", "version": "1.2.0", "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef", "size": 12345}}
```

- The lock records every cut, transitive ones included. A registry entry needs `source`,
  `registry`, `version`, `sha256` and `size`.
- A Git entry keeps `source: git`, `git`, `commit` and an optional tag-derived `version`, and
  never gains a registry digest by reinterpretation. Older Git entries without `source`
  still read.
- An unknown source type, or a mix of Git and registry fields, fails.

A locked install fetches the blob from the locked registry, verifies it, and installs it at
`cuts/<name>/`, without running install scripts. The lockfile is written atomically after a
complete, successful resolution, and a failed install never leaves a half-replaced cut.

## Publishing

`POST /v1/cuts/<name>/versions` takes one archive, as the exact uncompressed tar bytes with
`Content-Type: application/octet-stream`, and a credential with `publish:<name>`. The server:

1. validates it as `facet verify` does;
2. takes the version and dependencies from its `Cutfile`, and checks the name against the path;
3. stores the blob by digest and atomically creates the release record.

A first publish returns `201 Created`. Repeating an identical request returns `200 OK`;
different bytes for an existing version are rejected. Both successes return:

```json
{
  "protocol": 1,
  "name": "greeter",
  "version": "1.2.0",
  "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
  "size": 12345,
  "yanked": false
}
```

A client may send an `Idempotency-Key` header. The key is bound to the credential and the
body's digest, so reusing it for another body returns `409 idempotency_conflict`.

The client command:

```text
facet publish <cut-directory> --registry <https-url> --token <token>
```

facet validates the cut and the archive locally first. It passes the token to curl through
a temporary mode-0600 configuration file, removes the file afterwards, and never writes the
credential to the project or the lock.

## Yanks and takedowns

Each takes a JSON body with exactly one field, `reason`: a nonblank String of at most 1,024
bytes.

| Request | Needs | Effect |
|---|---|---|
| `POST /v1/cuts/<name>/versions/<version>/yank` | `manage:<name>` and ownership | Hidden from new resolution |
| `POST /v1/cuts/<name>/versions/<version>/unyank` | `manage:<name>` and ownership | Visible again |
| `POST /v1/cuts/<name>/versions/<version>/takedown` | `admin` | Removed from reads; locked installs fail |

- **Yank and unyank** return HTTP 200 with the full release record. They change only whether
  new resolution sees the release; the metadata and blob stay. Repeating the current state
  keeps the original audit event and reason.
- **Takedown** returns HTTP 200 with `protocol`, `name`, `version` and `taken_down: true`.
  Read APIs drop the release and locked installs get `404 not_found`. The version is never
  reused and its blob never replaced. The audit event keeps the digest and metadata for
  review. Repeats succeed without changing the reason or adding events, and unyank can't
  undo a takedown.

Publishes, yanks, takedowns, owner changes and credential changes go into an append-only
audit log. The release row, blob reference and audit event are durable before the request
succeeds.

## Owners

`GET /v1/cuts/<name>/owners` needs `admin`, or `manage:<name>` plus current ownership. It
returns HTTP 200 with `protocol`, `name`, and `owners`: `{owner, created_at}` records ordered
by subject. Subjects match credential subjects exactly, and timestamps are Unix seconds.
Owner lists aren't public.

`POST /v1/cuts/<name>/owners/add` and `.../owners/remove` need the same authorization and a
JSON body of exactly `owner` (nonblank, at most 256 bytes) and `reason` (nonblank, at most
1,024 bytes), at most 4,096 bytes in all. Both return the full owner list.

- Adding an existing owner or removing an absent one does nothing and adds no audit event.
- Removing the last owner returns `409 last_owner`, administrators included.
- A removed owner loses management and publishing access at once; their token's scopes
  alone don't keep it. Every retry rechecks authorization.
- Adding an owner doesn't issue credentials or grant scopes. An administrator can restore
  management access by adding an owner.

A change and its audit event commit in one SQLite transaction. Owner events use the actions
`owner_add` and `owner_remove`, with the affected subject in `target_owner` and the acting
subject and credential recorded as usual. Older audit records have a null `target_owner`.

## Audit inspection

`GET /v1/audit?after=0&limit=50` needs `admin`.

- `after` is a nonnegative signed 64-bit event ID (default 0), and `limit` is 1–100
  (default 50), both canonical decimal integers.
- An unknown or repeated parameter is `400 invalid_request`.

It returns HTTP 200 with `protocol`, `events` and `next_after`.

- Events are in increasing ID order, with `id`, `subject`, `action`, `cut_name`, `version`,
  `sha256`, `reason`, `created_at`, `credential_id`, `credential_scopes` (an array when
  recorded), `credential_expires_at` and `target_owner`. Fields that don't apply are null.
- Tokens and fingerprints are never returned. Credential events name the local operator in
  `subject` and the affected credential in `credential_id`.
- Pass a non-null `next_after` as `after` for the next page; null means no more events in
  this snapshot. New events may arrive between pages.
- Authorization and the page are read in one transaction, and a revocation applies from the
  next request. Reading the log adds no events.

## Request limits and request IDs

- The hosted service parses requests within bounds, and assigns each a request ID before
  parsing. Responses, including parser rejections, carry `X-Request-ID`, the same ID JSON
  errors and request logs use.
- A connection deadline or a capacity rejection closes the socket without a response.
- Limits are deployment settings, described in the application's README. The default upload
  limit is 25 MiB, and it can be raised up to the 56 MiB artifact limit.
- Clients retry transport failures a bounded number of times, keeping publishes idempotent.
- The service never logs raw URLs, headers, credentials or bodies.
