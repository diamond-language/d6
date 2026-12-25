# live

Tell browsers when something they watch has changed, across gremlin workers.

A page opens a WebSocket, names a scope it watches (a chat room, a project) with its
session token, and hears `{"type": "changed"}` each time that scope changes. It then fetches
what changed the usual way, such as a GraphQL query. The socket carries only these notices,
so it never sends data the client couldn't already read, and every permission check stays
in one place.

gremlin workers share no memory, so changes travel through a revision table: whoever
changes a scope bumps its revision, and each worker's tick reads the revisions its sockets
watch.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add live
facet install
```

This installs the cut into `cuts/live/`; load it with `require_cut "live"`.

## Usage

Create the table in a migration, and bump a scope wherever it changes, in the same
transaction as the change:

```ruby
require_cut "live"
require_cut "sqlite3"

db = SQLite3.open(":memory:")
Live::Revisions.statements().each() do |sql| db.execute(sql) end

# after inserting a chat message into room 7
Live::Revisions.bump(db, "room:7")
Live::Revisions.read(db, ["room:7"])   # => {"room:7": 1}
```

Give the hub a source object that answers two questions: which scope a token may watch,
and the current revisions. Each worker keeps its own hub in its context, routes the socket
path to `upgrade`, and calls `tick` from gremlin's `on_tick`:

<!-- doc-check: skip -->
```ruby
require_cut "gremlin"
require_cut "live"

class RoomAccess
  def initialize(state)
    @state = state
  end

  # The scope this token may watch, or nil to refuse. Asked again before every message.
  def authorize(token, scope)
    user = @state.user_for_token(token)
    if user == nil || !scope.match?("^room:[0-9]+$") then return nil end
    room_id = scope.split(":")[1].to_i()
    if @state.member?(room_id, user) then scope else nil end
  end

  def revisions(scopes) = Live::Revisions.read(@state.db(), scopes)
end

def hub(context) = context["live"] ||= Live::Hub.new(RoomAccess.new(app_state(context)))

def handler(request, context)
  if request["path"] == "/live" then return hub(context).upgrade(request) end
  # ... the rest of the app
end

def tick(context) = hub(context).tick()

gremlin_serve(8080, handler, threads: 4, tick_interval: 0.5, on_tick: tick)
```

`Live::Hub.new` also takes `max_connections:` (per worker, default 256),
`heartbeat_seconds:` (default 20), `subscribe_seconds:` (default 5), and
`allowed_origins:`. When `allowed_origins` is nil, an `Origin` must match the request's
`Host`, which suits a page and an API behind one host.

## The protocol

1. The client opens the socket and sends `{"token": "...", "scope": "..."}` as its first
   text message, within `subscribe_seconds`. Browsers can't set headers on a WebSocket,
   so the token travels in this message.
2. The server answers `{"type": "ready", "scope": ...}`, or closes with code 1008 and a
   reason.
3. From then on the server sends `{"type": "changed", "scope": ...}` when the scope's
   revision moves, and `{"type": "heartbeat"}` after `heartbeat_seconds` of quiet. Before
   each one it asks `authorize` again, and closes the socket with 1008 if the answer is
   now nil (the session ended, or access was taken away).

Several changes between two ticks arrive as one notice. A client should also refetch when
it reconnects, since it may have missed notices while the socket was down.

In a browser:

```js
function watch(scope, token, onChange) {
  const socket = new WebSocket(`${location.protocol === "https:" ? "wss" : "ws"}://${location.host}/live`);
  socket.onopen = () => socket.send(JSON.stringify({ token, scope }));
  socket.onmessage = (event) => {
    const message = JSON.parse(event.data);
    if (message.type === "ready" || message.type === "changed") onChange();
  };
  return socket;
}
```

## Notes

- `upgrade` answers 426 to a request that isn't a WebSocket upgrade, 403 to another site's
  origin, and 503 when the worker already holds `max_connections` sockets.
- Sends never wait on a slow client: a socket whose buffer is full is closed (see
  `websocket_try_send_text` in the websocket cut), and the client reconnects.
- `Live::Revisions` works on SQLite, PostgreSQL, MySQL and MariaDB connections.
