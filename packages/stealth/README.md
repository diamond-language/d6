# stealth

A "coming soon" page in front of an app that isn't released yet.

- A beta key lets someone in, and their browser stays in.
- An optional "Request an invite" button collects email addresses, for you to approve.
- Keys can have a number of uses and an end date, and revoking one puts out the people who used it.

It's middleware for [`rack`](https://github.com/diamond-language/d6/tree/main/packages/rack) chains.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add stealth
facet install
```

This installs the cut into `cuts/stealth/` along with `cookies` and `mjolnir`; load it with
`require_cut "stealth"`.

## One shared key

The smallest version has one key for everybody and no database:

```ruby
require_cut "gremlin"
require_cut "rack"
require_cut "stealth"

class Site
  def self.page(request, context) = [200, {"Content-Type": "text/html"}, "<h1>The app</h1>"]

  # Runs once per worker.
  def self.chain()
    gate = Stealth::Gate.new("Lantern", ENV["STEALTH_SECRET"],
      tagline: "A reading club for people who never finish books.",
      keys: [ENV["BETA_KEY"]])
    rack_compose([gate.call], Site.page)
  end

  def self.handle(request, context) = rack_run_chain(RackChain.get(Site.chain), 0, request, context)
end

gremlin_serve(8080, Site.handle, threads: 2)
```

`STEALTH_SECRET` signs the cookie: at least 32 random characters, such as `openssl rand -hex 32`
prints. Changing the secret puts everybody out, and changing `BETA_KEY` puts out the people who used
the old one. On launch day, take `gate.call` out of the chain.

Case, spaces and dashes in a key don't matter. It needs at least 8 letters and digits.

## Invites

With a database, each person gets their own key and visitors can ask for one. Add the tables in a
migration, and give the gate a `GuestList`:

```ruby
require_cut "stealth"

db = Mjolnir.open_sqlite(":memory:")
Mjolnir::Migrations.run(db, [["001_stealth", Stealth::GuestList.tables()]])   # => ["001_stealth"]

guests = Stealth::GuestList.new(Mjolnir::Repo.new(db))
gate = Stealth::Gate.new("Lantern", "a secret of 32 characters or more", guests: guests, invites: true)
```

Leave out `invites: true` to have keys without the button. For PostgreSQL, MySQL and MariaDB, give
the `Repo` its visitor, such as `Mjolnir::Repo.new(db, Arel::PostgreSQLVisitor.new())`.

| | |
|---|---|
| `guests.waiting()` | who asked and hasn't been approved, first come first |
| `guests.approve(email, uses, days)` | makes a key for them and returns it |
| `guests.mint(note, uses, days, code)` | makes a key for anyone, such as `"MEETUP-2027"` for a slide |
| `guests.keys()` | the keys and how often each was used |
| `guests.revoke(key_or_email)` | ends a key, and the visit of everyone who used it |

A key works 5 times unless you say otherwise, so one person can come in on a phone and a laptop. Keys
are stored as digests: `approve` and `mint` are the only time you see one.

**stealth doesn't send mail.** Send the key yourself, or a link that fills it in:
`https://lantern.example/stealth?key=THE-KEY`. Opening the link doesn't use the key up, so mail
scanners can't spend it. The person presses Enter.

### Approving people

`Stealth::Commands` is a small command line. Ship it with your app as, say, `bin/guests.d6`:

```ruby
require_cut "stealth"

guests = Stealth::GuestList.new(Mjolnir::Repo.new(Mjolnir.open_sqlite(ENV["DATABASE"])))
[status, text] = Stealth::Commands.run(guests, ARGV, "https://lantern.example/stealth")
puts(text)
exit(status)
```

```sh
d6 bin/guests.d6 waiting
d6 bin/guests.d6 approve ada@example.com bob@example.com --days 30
d6 bin/guests.d6 key the meetup --code MEETUP-2027 --uses 100
d6 bin/guests.d6 keys
d6 bin/guests.d6 revoke ada@example.com
```

## Settings

`Stealth::Gate.new(name, secret, ...)` also takes:

| | |
|---|---|
| `tagline:` | a sentence under the name |
| `accent:` | the color of the button and the light, as `"#rrggbb"` |
| `open:` | paths anyone can reach: `["/health", "/webhooks/"]`. One ending in `/` covers everything under it |
| `path:` | where the gate's pages are (`"/stealth"`) |
| `days:` | how long a browser stays in (90) |
| `secure:` | `false` lets the cookie work over plain HTTP, for development |
| `client:` | a function from a request to the visitor's address, for limiting attempts |
| `page:` | your own page, below |

### Your own page

`page:` is a function that gets a Hash and returns HTML. Your page needs a form that POSTs `key` and
`to` to `key_action`, and, when `invites` is true, one that POSTs `email` to `invite_action`.

```ruby
require_cut "stealth"

def soon(view)
  problem = view["error"] == nil ? "" : "<p role=\"alert\">#{view["error"]}</p>"
  <<~HTML
    <!doctype html>
    <title>#{view["name"]}</title>
    <h1>Not yet.</h1>
    #{problem}
    <form method="post" action="#{view["key_action"]}">
      <input name="key" aria-label="Beta key" required>
      <input type="hidden" name="to" value="#{Stealth::Page.escape(view["to"])}">
      <button>Come in</button>
    </form>
  HTML
end

gate = Stealth::Gate.new("Lantern", "a secret of 32 characters or more", keys: ["friends-of-ada"], page: soon)
```

The Hash has `name`, `tagline`, `invites`, `asked` (they just asked for an invite), `error`, `error_in`
(`:key` or `:invite`), `key`, `email`, `to`, `key_action` and `invite_action`. `key`, `email` and `to`
come from the visitor, so escape them. The built-in page sends a strict `Content-Security-Policy`;
yours sends its own.

## A frontend that nginx serves

The gate covers the requests that reach d6. If nginx serves your frontend's files itself, have it ask the
gate first. `/stealth/check` answers `204` for people who are in and `401` for everyone else:

```nginx
location / {
    auth_request /stealth/check;
    error_page 401 = @outside;
    root /srv/lantern/public;
    try_files $uri /index.html;
}

location = /stealth/check {
    internal;
    proxy_pass http://127.0.0.1:8080;
    proxy_pass_request_body off;
    proxy_set_header Content-Length "";
}

location /stealth {
    proxy_pass http://127.0.0.1:8080;
    proxy_set_header X-Real-IP $remote_addr;
}

# The app sees the address they asked for, and the gate answers with its page.
location @outside {
    proxy_pass http://127.0.0.1:8080;
}
```

Your API's own `location` needs no change, since those requests go through the gate already.

## Limits

- Wrong keys are limited to 10 in 15 minutes for each address, and invite requests to 5 an hour. An
  IPv6 address counts as its /64 network, since one visitor normally has all of it. Each
  worker counts by itself. Behind a proxy on the same machine, the proxy must send `X-Real-IP` or
  `X-Forwarded-For`, or attempts aren't limited.
- Addresses on the waitlist aren't verified. The key you mail goes only to the address's owner.
- With a `GuestList`, each request from someone who's in looks their key up, which is one query by
  primary key.
- Don't let a CDN cache pages behind the gate: it would show them to everyone.
