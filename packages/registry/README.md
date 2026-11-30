# registry

Storage primitives for the d6 cut registry: the SQLite schema, a content-addressed blob
store, the authenticated publish transaction, and the HTTP adapter `Registry::API`. A
runnable service, with its local credential commands, lives in `applications/registry`
in the d6 repository.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add registry
facet install
```

This installs the cut into `cuts/registry/` along with `mjolnir` and `arel`; load it with `require_cut "registry"`.

## Blob store

- `BlobStore.read` checks the stored bytes against their digest and raises `IOError` for a
  corrupt or incomplete file.
- `contains?` only says whether the file exists; `intact?` also hashes it.
- A duplicate `put` raises `IOError` and leaves the existing file alone.
- Blob files are private to the service account (mode 0600). `BlobStore.new(root, true)`
  makes the root group-readable and every blob mode 0640, for a proxy that serves them
  directly.

Writes use `File.publish`: sync a private temporary file, hard-link it to the digest path
without replacing anything, remove the temporary name, then sync the directory. The root
must be an existing, trusted directory on a local filesystem that supports hard links and
directory sync.

- A crash before the link can leave `.diamond-publish-*` staging files. Digest lookup
  ignores them, and they can be removed while no writer is running.
- A failure after the link can leave a complete published file even though the call
  raised. Verify that file before recording a release or retrying; the publisher does this
  itself.

Run `make test-registry-package` from the repository root. It checks the exception types,
unchanged bytes after a duplicate write, rejection of invalid digests, and detection of
corrupt files.

## Publish transaction

Create a `Registry::Publisher` from an initialized SQLite connection, a `BlobStore`, an
existing private staging directory, and the trusted absolute path to the `facet`
executable. Run the schema migration once at startup, before opening worker connections,
and give each worker its own connection.

```ruby
publisher = Registry::Publisher.new(db, store, staging_path, facet_path)
result = publisher.publish(name, archive_bytes, bearer_token, idempotency_key)
```

The idempotency key defaults to an empty String. The result holds the protocol, name,
version, sha256, size, yanked, and an internal `created` flag. An HTTP adapter removes
`created` and uses it to choose status 201 or 200.

### Credentials

An operator-issued credential stores the SHA-256 digest of a random token, a subject, a
JSON array of scopes, and optional expiry and revocation times. Use at least 256 random
bits per token.

- Publishing needs the `publish:<name>` scope. For an existing cut, the subject must also
  be an owner.
- The first successful publish of an unused name claims it for that subject and audits
  the claim.

### What a publish does

- The archive is held in memory (at most 56 MiB) and checked with
  `facet verify --sha256 ... --json`. Package code never runs.
- An immediate SQLite transaction serializes authorization, claims, releases, audit
  records and idempotency keys. The archive is checked before that transaction, and the
  credential, ownership and idempotency key are checked again inside it.
- The blob is synced before the transaction commits. SQLite runs with `synchronous=FULL`,
  and this single-node design needs local durable storage.
- Uploading an identical archive again returns the existing release, with no extra audit
  event and no change to its yank status. A name under a takedown can't be republished.

### Failures

- A failed database operation leaves no partial metadata. A complete orphan blob may
  remain; a retry verifies and syncs it.
- A corrupt existing blob fails closed and needs an operator to repair it. Nothing
  garbage-collects blobs.
- A refusal raises a subclass of the sealed `Registry::Failure` (`Unauthorized`,
  `Forbidden`, `NotFound`, `InvalidRequest`, `InvalidArchive`, `PayloadTooLarge`,
  `ReleaseExists`, `IdempotencyConflict`, `LastOwner`) whose message is the protocol's
  error code. Filesystem failures propagate as `IOError`. The HTTP adapter maps both to
  protocol responses.

`Publisher#record_missing_details` fills in display details for releases published before
they were recorded, and returns how many it recorded and skipped.

## HTTP adapter

`Registry::API.new(db, store, publisher, base_path, blob_redirect)` takes the same
initialized connection and storage objects as the publisher. `call(request)` returns a
Rack-style `[status, headers, body]` response.

- `base_path` defaults to empty.
- A non-empty `blob_redirect`, such as `/_blobs/`, answers a blob request with an
  `X-Accel-Redirect` to that location plus the digest, instead of the bytes.
- Request header names must be lowercase, as the HTTP parser makes them.
- Each service worker keeps its own API instance and SQLite connection.

The adapter serves version indexes, release metadata, digest-addressed blobs, publishing,
audited yank, unyank and takedown, ownership management, and audit inspection for
administrators. Its JSON leaves out the publisher's `created` flag.

- Only releases without a takedown reason serve blobs, and orphan files are never served.
- A storage integrity failure returns an internal error and no bytes.

Run `make test-registry-http` to exercise the adapter through real HTTPS and facet,
including SemVer ordering and installing transitive dependencies.

## Administration

`Registry::Administration` issues and revokes credentials and changes release state.

- A release change authenticates inside an immediate transaction and records the
  credential, reason, release identity and digest together. A retried change doesn't add
  a second audit event.
- For local credential events, `subject` is the operator's label and `credential_id`
  names the affected credential. No raw credential is ever recorded.
- The application's CLI has issue, list, rotate and revoke commands, guarded by
  filesystem permissions.

Ownership changes also run in immediate transactions, protect the last owner, and record
the affected subject in `target_owner`. The schema migration adds that column without
rebuilding existing audit records. Ownership and audit reads use read transactions, so
authorization and data come from the same snapshot. Audit pages use event-ID cursors and
hold at most 100 records.
