# d6 1.8.0

d6 1.8 adds accounts and email for GraphQL apps, single-quoted strings, and
string literals up to 16 MiB. It has one breaking change, to backslashes in
`sub` and `gsub` replacements.

## Breaking: backslashes in `sub` and `gsub`

A replacement keeps a backslash unless it starts `\0`-`\9`, `\&`, or `\\`, as in
Ruby. `"a".sub("a", "x\\y")` now gives `x\y`; it used to give `xy`.

Backreferences such as `\1` work as before. If you relied on a backslash
disappearing, remove it from the replacement.
[Regular expressions](collections.md#sub-gsub-and-scan)

## Accounts for GraphQL apps

The new `heimdall` cut provides accounts for GraphQL apps on mjolnir:

- bcrypt passwords, with sign-in timing that doesn't reveal which emails exist
- bearer-token sessions stored as digests
- single-use reset and verification tokens
- rate limits shared by every worker, on SQLite or PostgreSQL
- a retrying mail outbox, and the `@auth` schema directive

`facet new graphql <path> --auth` generates an API with sign-up, sign-in,
password reset, email verification and account deletion, with tests for each.

The new `resend` cut sends that mail through the Resend HTTPS API.
`Resend.sender` plugs into `Heimdall::Mailer`, and `bin/resend-sendmail.d6`
stands in for sendmail.

## Strings

- Single-quoted strings keep their text as written: `'C:\temp\#{x}'` has no
  interpolation, and only `\\` and `\'` are escapes. `require` and
  `require_cut` accept either quote.
- String literals and heredocs can be up to 16 MiB. They used to stop at 4096
  bytes.
- An error inside `#{...}` on a later line of a multi-line string reports that
  line's column.

## Modules

Inside a module's instance method, a bare `name(...)` calls the including
object's method, as it already did inside a class. A class's override answers.

## Logging

`logger` 0.6.0 writes fields in text lines as `key=value`. Its new `"auto"`
format writes text on a terminal and JSON everywhere else. `RequestLogging`
logs one info line per request, and `RequestLogging.annotate` adds a handler's
fields to that line. `gremlin` 0.5.13 uses `"auto"` for its own lines.

## Cut versions

| Cut | Version |
|---|---|
| Gremlin | 0.5.13 |
| Heimdall | 0.1.0 |
| Logger | 0.6.0 |
| Resend | 0.1.0 |

## Fixes

Gremlin 0.5.12 reads large request bodies in linear time. A 6 MB body takes
0.14 seconds, down from 4.3. Compile errors on very long lines show 160 columns
around the caret.

## Documentation

The collections, types and errors, and functions reference pages have a
heading for each topic, and their string and BCrypt sections match current
behavior.

[Release and downloads](https://github.com/diamond-language/d6/releases/tag/v1.8.0)
