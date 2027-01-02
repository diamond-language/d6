# heimdall

Accounts for d6 GraphQL apps built on `mjolnir`. It handles:

- passwords (bcrypt, with a 72-byte limit and timing that doesn't reveal
  which emails exist);
- bearer-token sessions;
- single-use email tokens for password reset and email verification;
- rate limits shared by every worker;
- a mail outbox;
- the `@auth` schema directive.

It works on SQLite and PostgreSQL, with integer or string ids.

`facet new graphql --auth` generates a working app wired to heimdall.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add heimdall
facet install
```

This installs the cut into `cuts/heimdall/` along with `mjolnir` and `graphql`; load it with `require_cut "heimdall"`.

Hashing a password needs `BCrypt.hash`. That works on glibc Linux with
libxcrypt, which the d6 packages use, and in the static portable build, which
bundles libxcrypt. A d6 built natively on musl, FreeBSD or macOS can't
generate a bcrypt salt, so sign-up and password changes fail there with
"BCrypt.hash is not supported", while sign-in still works
([portability](https://github.com/diamond-language/d6/blob/main/docs/portability.md)).

## Tables

`Heimdall::Migrations.statements(dialect, id_type, session_tables)` returns
the `CREATE TABLE` statements. Run them in a migration. `dialect` is
`"sqlite"` or `"postgres"`. `id_type` is `:int` (ids the database assigns) or
`:string` (32 random hex characters made by Heimdall). `session_tables` maps
each sessions table to its accounts table. The statements are a migration's
steps, after the one that creates your accounts table:

```ruby
require_cut "mjolnir"
require_cut "heimdall"

def migrations() = [
  ["001_users", ["CREATE TABLE users (id INTEGER PRIMARY KEY, email TEXT NOT NULL UNIQUE, handle TEXT NOT NULL, password_digest TEXT NOT NULL, email_verified_at INTEGER)"]],
  ["002_heimdall", Heimdall::Migrations.statements("sqlite", :int, {"user_sessions": "users"})]
]
db = Mjolnir.open_sqlite(":memory:")
Mjolnir::Migrations.run(db, migrations())   # => ["001_users", "002_heimdall"]
```

The tables are:

| Table | Holds |
|---|---|
| one sessions table per kind of account | `owner_id`, `token_digest`, `expires_at`, `created_at` |
| `account_tokens` | reset and verify tokens: `kind`, `account_id`, `purpose`, `token_digest`, `expires_at` |
| `rate_limits` | `bucket`, `window_start`, `count` |
| `mail_outbox` | `to_address`, `subject`, `body`, `attempts`, `next_attempt_at` |

Your accounts table is your own. Heimdall needs its `id`, `email`,
`password_digest` and `email_verified_at` (epoch seconds, NULL until
verified) columns.

## Setup

```ruby
store = Heimdall::Store.new(Mjolnir::Repo.new(db), :int)
users = Mjolnir::Schema.new("users", {"id": :int, "email": :string, "handle": :string,
  "password_digest": :string, "email_verified_at": :int}, build_user)

mailer = Heimdall::Mailer.new(store, Heimdall::Mailer.command_sender("sendmail -t", "Ada <ada@example.com>"),
  logger: logger)
realm = Heimdall::Realm.new("user", users,
  Heimdall::Sessions.new(store, "user_sessions", "ust_"),
  Heimdall::AccountTokens.new(store), Heimdall::RateLimiter.new(store), mailer,
  app_name: "Ada", reset_url: "https://ada.example/reset?token={token}",
  verify_url: "https://ada.example/verify?token={token}")
```

Pass a nil sender to turn mail off. With the sender `:queue`, the mailer only
queues messages and another process delivers them, such as a timer job with
its own Mailer on the same table. `Mailer.log_sender(logger)` and
`Mailer.directory_sender(dir)` help in development. A sender is any function
that takes the outbox row and returns true once the message is handed off.

Mail services can take seconds to answer, so send from a thread of its own. Start it before the server:

<!-- doc-check: skip -->
```ruby
def build_mailer()
  store = Heimdall::Store.new(Mjolnir::Repo.new(Mjolnir.open_sqlite("shop.sqlite3")), :int)
  Heimdall::Mailer.new(store, Heimdall::Mailer.command_sender("sendmail -t", "Shop <hello@shop.example>"))
end

Heimdall::Mailer.start(build_mailer)
gremlin_serve(8080, handler)
```

The workers' own mailers then only queue: give them the `:queue` sender. Calling `mailer.deliver_due()` from a
worker's tick works too, but that worker answers no requests until each message is sent.

A program that does more after `gremlin_serve` returns should give `start` a `token:` from the `cancellation` cut and
cancel it then: d6 waits for every thread before it exits.

An app with several kinds of account builds one Realm per kind. Each needs its
own sessions table and token prefix; the realms share the rest. For example,
Pheint has developers (`pdt_`) and players (`ppt_`).

## Requests

Put the caller in the GraphQL context, and register the directive:

```ruby
context = {"principal": Heimdall.principal([realm], request["headers"]["authorization"]),
           "client_ip": Heimdall.client_address(request)}
app.directive("auth", Heimdall.directive(Heimdall.roles([realm])))
```

```graphql
directive @auth(as: Role!) on FIELD_DEFINITION
enum Role { ANY VERIFIED USER }

type Query { me: User! @auth(as: ANY) }
```

`Heimdall.roles` gives `ANY`, `VERIFIED`, and each realm's kind in capitals.
Add your own roles to the Hash it returns: each value is a function of the
context that raises to refuse.

In resolvers, `Heimdall.account!(context)` returns the signed-in account.
`Heimdall.verified!(context)` also requires a verified email.

To limit requests as a whole, not just the account flows, put a
`Heimdall::RequestLimits` in front of the endpoint. It counts each request
against its address (300 a minute) and its account (600 a minute), and
mutations against a tighter write limit (120 a minute per account, 60 per
address signed out), answering `429` with `RATE_LIMITED` and `Retry-After`.
An IPv6 address counts as its /64 network, here and in the account flows,
because one visitor normally has all of it. `Heimdall.address_key(address)`
gives the same for a limit of your own.
Each limit counts the last full period, minute or hour, as a sliding window would, so a
burst that straddles the turn of a period still adds up. `Retry-After` and the lockout
messages give the real wait:

```ruby
limits = Heimdall::RequestLimits.new(limiter)

def serve_graphql(schema, realm, limits, request)
  context = {"client_ip": Heimdall.client_address(request)}
  refused = limits.check_address(context)   # before the session lookup
  if refused != nil then return refused end
  context["principal"] = Heimdall.principal([realm], request["headers"]["authorization"])
  refused = limits.check_principal(context)
  if refused != nil then return refused end
  GraphQL::Endpoint.call(schema, request, context, before: limits.writes())
end
```

The numbers are the limiter's `request_ip`, `request_principal`, `write_ip`
and `write_principal` policies.

## Housekeeping

Expired sessions and tokens stop working by themselves, but their rows stay. Call a
`Heimdall::Housekeeping` from every worker's tick; one worker an hour deletes them:

```ruby
housekeeping = Heimdall::Housekeeping.new([realm])
housekeeping.run()   # the counts it deleted, or nil when it isn't this worker's turn
```

An app with its own cleanup thread calls `housekeeping.sweep()` there instead.

## Flows

| Realm method | Does |
|---|---|
| `password_digest!(password)`, `email!(email)` | the checks for your sign-up mutation |
| `throttle_signup!(ip)` | 10 sign-ups an hour per address |
| `start_session(account)` | signs in an account you just created |
| `sign_in(email, password, ip)` | locks out after 10 failures per email, 5 per email and address, 30 per address, in 15 minutes |
| `change_password(account, current, new, keep_session)` | signs out every other session |
| `request_reset(email, ip)` / `reset_password(token, new, ip)` | always answers true; a reset signs out everywhere |
| `send_verification(account)`, `request_verification(account)`, `verify_email(token, ip)` | email verification |
| `request_verification_by_email(email, ip)` | resend verification before sign-in; always true, like `request_reset` |
| `delete_account(account, password) do ... end` | checks the password, runs your block, drops sessions and tokens |

Wrong reset and verify tokens count against the client address: 20 an hour.
To change a limit, pass `{"signin_fail_ip": [50, 900]}` to `RateLimiter.new`.
Add policies of your own the same way, and use them with `check_request!`.

Errors use `GraphQL::Fail.signal` with these codes: `UNAUTHENTICATED`,
`FORBIDDEN`, `RATE_LIMITED`, and `BAD_USER_INPUT` for invalid input. Pass
`invalid_code:` to `Realm.new` to use another code for invalid input.
