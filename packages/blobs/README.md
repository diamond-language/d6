# blobs

Store uploaded files by the SHA-256 of their bytes, judge them by what they contain, and
clear out the ones nothing uses any more.

- **Content-addressed:** a file lives at `DIR/ab/abcdef...`. Identical uploads share one
  file, and a name can never point at different bytes.
- **Atomic and durable writes:** a reader never sees half a file, and two workers storing
  the same bytes at once both succeed.
- **Sniffing:** `Blobs.sniff` names PNG, JPEG, GIF, WebP, BMP, PDF, ZIP and gzip from
  their first bytes, so an upload is never trusted for its file name or claimed type.
- **Sweeping without bookkeeping:** `sweep` deletes files no row names once they have
  gone untouched for a grace period. Storing bytes again refreshes the file, so a
  duplicate upload can't be swept out from under its new owner.

Rows in your database hold the SHA-256; the store holds the bytes.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add blobs
facet install
```

This installs the cut into `cuts/blobs/`; load it with `require_cut "blobs"`.

## Usage

```ruby
require_cut "blobs"

store = Blobs::Store.new(Dir.mktmpdir("uploads-"))
bytes = [137].pack("C") + "PNG\r\n" + chr(26) + "\n" + "pixels"

Blobs.refusal(bytes, 5 * 1024 * 1024, ["image/png", "image/jpeg"])   # => nil
stored = store.put(bytes)
stored["type"]                          # => "image/png"
store.get(stored["sha256"]) == bytes    # => true
```

`Blobs.refusal(bytes, max_bytes, types)` says why an upload should be refused (empty, too
large, or not one of `types`), or nil.

### An upload endpoint

Browsers can send a file's raw bytes as the body of a `PUT` or `POST`, which avoids both
multipart parsing and the third larger body that base64 in a JSON request costs. A gremlin
handler might do this:

<!-- doc-check: skip -->
```ruby
def self.upload(request, context)
  user = App.signed_in(request, context)
  if user == nil then return App.error(401, "UNAUTHENTICATED", "sign in to upload") end
  bytes = request["body"] || ""
  reason = Blobs.refusal(bytes, 8 * 1024 * 1024, ["application/zip", "image/png"])
  if reason != nil then return App.error(422, "BAD_USER_INPUT", reason) end
  stored = App.store(context).put(bytes)
  upload = App.record_upload(context, user, stored)   # a row holding sha256, size, type
  App.json(201, {"id": upload["id"], "sha256": stored["sha256"]})
end
```

Raise gremlin's body limit to match (`limits: {"body_bytes": 8 * 1024 * 1024}`; it is 1 MiB by default).

### Photos

A phone writes where it was into every photo it takes. Take that out before anyone else can download the file:

<!-- doc-check: skip -->
```ruby
clean = Blobs.without_metadata(bytes)
if clean == nil then return App.error(422, "BAD_USER_INPUT", "that picture is damaged") end
stored = App.store(context).put(clean)
```

It cleans JPEG, PNG and WebP by their structure, so the picture loses no quality. Everything else comes back as it was,
including HEIC photos and videos, which can hold a place too.

### Serving files

`store.path(sha256)` is the full path and `store.relative_path(sha256)` the part below the
store's directory, for a web server that sends files itself. With nginx:

```nginx
location /internal/blobs/ {
    internal;
    alias /var/lib/app/blobs/;
}
```

and the app answers `[200, {"X-Accel-Redirect": "/internal/blobs/" + store.relative_path(sha), "Content-Type": type}, ""]`
once it has checked the reader may have the file.

### Sweeping

Delete rows freely; sweep files later, from one worker on a timer:

<!-- doc-check: skip -->
```ruby
referenced = db.query("SELECT sha256 FROM uploads").map() do |row| row["sha256"] end
store.sweep(referenced, grace_seconds: 86400)   # => how many files it deleted
```

The grace period covers a file stored but not yet saved in a row, so make it longer than an
upload can take to be claimed. Read `referenced` from the same database the rows live in,
just before the sweep.

## Notes

- Every method that takes a name checks it is 64 lowercase hex digits first, so a name from
  a request can't reach outside the store.
- `store.names()` lists what the store holds; files of any other shape in the directory are
  ignored.
- `delete(sha256)` removes a file at once, whatever still names it; prefer `sweep`.
