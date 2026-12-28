# graphql_server

The server around a GraphQL API with accounts: one object that answers `/graphql`, `/schema.graphql`, `/health` and
routes of your own. Every GraphQL request passes [`heimdall`](https://cuts.rolld6.codes/packages/heimdall)'s rate
limits, is signed in, is logged with its timings through `logger`, and is measured when OpenTelemetry is set up.
Goblin, Pheint, Skindicate, Summit and WhatUp run on it.

Requires d6 2.6 or later.

```json
{"dependencies": {"graphql_server": {"registry": "https://cuts.rolld6.codes", "version": "^0.1.0"}}}
```

```ruby
require_cut "graphql_server"
require_cut "gremlin"
require "lib/shop"   # Shop.schema, and ShopState with limits() and realm()

class Shop
  SCHEMA_TEXT = File.embed("schema.graphql")

  def self.state(context) = ShopState.new("shop.sqlite3")

  def self.server() -> GraphQL::Server
    @@server ||= GraphQL::Server.new("shop", Shop.schema, Shop.state, schema_text: SCHEMA_TEXT,
        logger: Logger.app("shop", "production"), environment: "production")
      .route("POST", "/photos", Photos.upload, admit: true, write: true, max_body: 8 * 1024 * 1024)
      .route("GET", "/photos/{id}", Photos.show)
  end

  def self.call(request, context) = Shop.server().call(request, context)
end

gremlin_serve(8080, Shop.call)
```

## Where a request goes

1. The request log, OpenTelemetry's measurement, security headers, then your `middleware`.
2. Your routes, in the order you added them, then `/graphql`, `/schema.graphql` and `/health`.
3. For `POST /graphql`: the limit on its address, the body and query checks, the session lookup, the limits on its
   account and on changes, `prepare`, then the query.

Resolvers find these in their context: `state`, `client_ip`, `principal` (`nil` for a visitor) and what `prepare` added.

## Routes

`{id}` stands for one part of the path, and `{path...}` at the end for all that is left. The handler reads them from
`request["params"]`. A handler is a class method that takes the request and the worker's context. It returns
`[status, headers, body]`, or `nil` when it has taken over the connection, as a WebSocket upgrade does.

| Option | What it does |
|---|---|
| `admit: true` | rate limits and signs in the request first; the handler finds the result in `request["caller"]` |
| `write: true` | with `admit`, also counts it against the limit on changes |
| `max_body: bytes` | allows a larger body than the server's 1 MiB. Raise gremlin's own `body_bytes` limit too |

## Several kinds of account

`principal` replaces the session lookup. It takes the request and the state, and returns a principal, `nil` for a
visitor, or a response that refuses the request:

```ruby
def self.principal(request, state)
  key = request["headers"]["x-game-key"]
  if key != nil then return GameKeys.principal(state, key) end
  Heimdall.principal([state.players(), state.developers()], request["headers"]["authorization"])
end
```

## Tests

A test calls the server with a request and a context of its own, and needs no port:

```ruby
response = Shop.call({"method": "POST", "path": "/graphql", "headers": {}, "body": JSON.stringify({"query": "{ me { name } }"})}, {})
```
