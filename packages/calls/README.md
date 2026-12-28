# calls

Voice and video calls in the browser, for rooms your app chooses, across gremlin workers.

Each person's browser joins a room over a WebSocket. The server relays the WebRTC offers,
answers and ICE candidates between the people in the room, and tells everyone who is there
and whether they are muted or sharing video. The audio and video themselves go browser to
browser, or through a TURN relay when a network blocks that, never through your server.

Every browser connects to every other one, so a room suits a small group. The default limit
is 8 people. For bigger calls, or a sharp screen share with several viewers, add a
[media server](#a-media-server).

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add calls
facet install
```

This installs the cut into `cuts/calls/`; load it with `require_cut "calls"`.

## Usage

Create the tables in a migration:

```ruby
require_cut "calls"
require_cut "sqlite3"

db = SQLite3.open(":memory:")
Calls::Rooms.statements().each() do |sql| db.execute(sql) end
Calls::Rooms.participants(db, ["project:1"])   # => {"project:1": []}
```

Give the hub a database connection and a source object that says who may join a room.
`authorize` returns the caller's user id and display name, or a String that the browser
shows as the reason it can't join. Each worker keeps its own hub in its context, routes the
socket path to `upgrade`, and calls `tick` from gremlin's `on_tick`:

<!-- doc-check: skip -->
```ruby
require_cut "gremlin"
require_cut "calls"

class CallAccess
  def initialize(state)
    @state = state
  end

  # Asked when a browser joins, and again every 10 seconds while it stays.
  def authorize(token, room)
    user = @state.user_for_token(token)
    if user == nil then return "Sign in again to join this call" end
    if !room.match?("^project:[0-9]+$") then return "No such call" end
    project_id = room.split(":")[1].to_i()
    if !@state.member?(project_id, user) then return "You are not in this project" end
    {"user_id": user["id"].to_s(), "name": user["name"]}
  end

  # Optional: this worker changed who is in the room or their state.
  def changed(room)
    @state.bump_sidebar(room)
  end
end

def calls(context)
  context["calls"] ||= Calls::Hub.new(app_state(context).db(), CallAccess.new(app_state(context)),
    stun_urls: ["stun:stun.example.com:3478"], turn_urls: ["turn:turn.example.com:3478"],
    turn_secret: ENV["TURN_SECRET"])
end

def handler(request, context)
  if request["path"] == "/calls" then return calls(context).upgrade(request) end
  # ... the rest of the app
end

def tick(context) = calls(context).tick()

gremlin_serve(8080, handler, threads: 4, tick_interval: 0.5, on_tick: tick)
```

A user is in one call at a time: joining a second room ends their first connection.

`Calls::Hub.new` also takes:

- `max_participants:`: people per room, default 8.
- `max_viewers:`: people per room who [only watch](#watching-and-transmitting), default 100.
- `max_connections:`: sockets per worker, default 256.
- `recheck_seconds:`: how often `authorize` is asked again, default 10.
- `prefix:`: the table prefix, default `"call"` (tables `call_admission`, `call_participants` and `call_signals`).
- `allowed_origins:`: when nil, an `Origin` must match the request's `Host`. That suits a
  page and an API behind one host.

With `turn_secret`, each browser gets a TURN username and credential that expire after a
day. They're in the form coturn checks with `use-auth-secret` and `static-auth-secret`, so
the secret itself never reaches a browser.

- `media:`: a `Calls::LiveKit`, described next.

## A media server

With every browser sending to every other one, a shared 1080p screen with four viewers takes
four uploads. [LiveKit](https://livekit.io) is a media server you run beside your app: each
browser sends once, and it passes that on. Give the hub its address and one pair from its
`keys` setting:

<!-- doc-check: skip -->
```ruby
media = Calls::LiveKit.new("wss://media.example.com", ENV["LIVEKIT_KEY"], ENV["LIVEKIT_SECRET"],
  api_url: "http://127.0.0.1:7880")   # how this app reaches it, when that differs
Calls::Hub.new(db, access, media: media, max_participants: 25)
```

The socket works the same way, and still decides who is in the call. `ready` gains
`"media": {"url": ..., "token": ...}`, for `room.connect(url, token)` in LiveKit's browser
library. A participant's LiveKit identity is their `id` in the participant list. Browsers
send no `signal` messages then, and publish tracks with LiveKit's own sources to tell a
camera from a screen.

A token lasts a minute, long enough to connect. When a connection to the call ends, for any
reason, the hub also removes that browser from LiveKit. Set `token_revocation: {enabled: true}` in
LiveKit's configuration, so that it refuses the tokens a removed browser still has. Every few seconds
the hub also compares LiveKit's list of people with its own, and removes anyone it doesn't know.
Recorders and agents may stay, but a program that joins these rooms as an ordinary participant is
removed too.

## Watching and transmitting

With a media server, `authorize` can also say what each person may send. Leave `"transmit"`
out and they may send everything. List some of `"microphone"`, `"camera"` and `"screen"` to
allow only those, or give an empty list to let them only watch:

<!-- doc-check: skip -->
```ruby
def authorize(token, room)
  # ...
  {"user_id": user["id"].to_s(), "name": user["name"], "transmit": @state.stage_permissions(room, user)}
end
```

After changing someone's permission, call `Calls::Rooms.recheck(db, room)`. Every worker then
asks `authorize` about the people in that room at its next tick, instead of within
`recheck_seconds`. LiveKit enforces the answer: it refuses tracks a person may not send, and
stops the ones they're already sending, whatever their browser does. Browsers that connect
straight to each other can't be held to a limit, so without a media server the hub raises an
error when `authorize` returns one.

People who only watch are counted, not listed. They have their own limit, `max_viewers`, and
don't take a place from those who take part. When someone watching gets a permission but the
call already has `max_participants`, they go on watching until there's room.

Each viewer costs the media server's upload, so set the limit for your machine, and
LiveKit's own `room.max_participants` above both limits together.

## The browser

`lib/calls/browser/` holds the other half in TypeScript: `CallClient` joins, reconnects, sends the
microphone, camera and screen, mutes, tells who is speaking and keeps a phone awake. It
speaks the protocol below, both browser to browser and through a media server. It draws nothing
and needs no framework.

Copy it into your web app, and copy it again whenever you update the cut:

```sh
cp -r backend/cuts/calls/lib/calls/browser/. frontend/src/calls/
```

A check in CI keeps the copy honest: `diff -r backend/cuts/calls/lib/calls/browser frontend/src/calls`.
The web app needs `livekit-client` (2.x) from npm. The code loads it only when a call uses a
media server.

Make one client for the page. In React:

```ts
import { useSyncExternalStore } from "react";
import { CallClient } from "./calls/client";

export const calls = new CallClient({ path: "/calls", appName: "Notes", storage: "notes.calls" });
export const useCalls = () => useSyncExternalStore(calls.subscribe, calls.getSnapshot);
```

From a click, `calls.join(token, { id: "project:1", name: "Launch" })`, then `calls.leave()`. The
state holds `status`, `room`, `error`, your own `muted`, `deafened`, `camera`, `screen` and
`speaking`, and a `peers` list whose `audio`, `camera` and `screenShare` streams go into your
`<audio>` and `<video>` elements. The other methods are `toggleMute`, `toggleDeafen`,
`toggleCamera`, `toggleScreen`, `toggleSilenced(userId)`, `toggleShareSound(userId)`,
`setShareMode`, `level(id)` and `dismissError`.

To let people watch without the browser asking for their microphone, join with
`calls.join(token, room, { watch: true })`. The state's `transmit` lists what this person may
send now, so show only those buttons, and `viewers` counts the people watching. A new permission
turns nothing on by itself. One taken away turns off the camera, screen or microphone it covered.

With several pictures on the page, `setVideoSize(peer.id, "camera", "low")` receives a small
copy for a tile; `"medium"`, `"high"` and `"off"` are the others. Without a call to it, each
picture arrives at `"high"`. It has no effect without a media server.

More options:

- `cameraHeight:` is the camera picture to ask for, 720 by default. Use 1080 for a main stage.
- `cameraFacing:` opens a phone's `"environment"` (back) or `"user"` (front) camera first.
  `switchCamera()` turns to the other one at any time.
- `microphoneSound: "music"` sends the sound of a room as it is, in stereo through a media server.
  The default, `"voice"`, removes echo and background noise, which ruins a concert.
- `screenSound:` also offers the sound of a shared tab, window or computer. Off by default.
- `shareMode:` is `"detail"` (sharp text, the default) or `"motion"` (smooth games and video)
  until the user picks one.
- `endedMessage:` is shown when the server ends a call without a reason.

A browser gives out the microphone and camera only on HTTPS or localhost.

## Outside the socket


- `Calls::Rooms.participants(db, rooms)` returns who is in each room, for a sidebar.
- `Calls::Rooms.viewers(db, rooms)` counts the people only watching each room.
- `Calls::Rooms.recheck(db, room)` applies changed permissions at once.
- `Calls::Rooms.active(db, rooms)` lists the rooms with someone taking part.
- `Calls::Rooms.close(db, room)` ends a room's calls, for when the thing it belongs to is
  deleted.
- `Calls::Rooms.reset(db)` clears participants and signals, for a server starting with no sockets open.

## The protocol

1. The browser opens the socket and sends
   `{"type": "join", "token": ..., "room": ..., "muted": false, "deafened": false}` as its
   first message. It has 5 seconds to send it.
2. The server answers `{"type": "ready", "id": ..., "iceServers": [...], "transmit": [...]}`, with `"media"`
   too when there is a media server. `transmit` lists what this browser may send. `id` names this
   connection to the others, and `iceServers` goes straight into `new RTCPeerConnection`.
   A refused join is closed with code 1008 and a reason, such as `"This call is full"`.
3. The server then sends `{"type": "participants", "participants": [...], "viewers": 0}` whenever the
   room changes. Each participant has `id`, `userId`, `name`, `muted`, `deafened`, `video`,
   `screen`, `cameraStream`, `screenStream` and `transmit`, oldest connection first. When this
   browser's permissions change, it sends `{"type": "transmit", "transmit": [...]}`.
4. The browser sends:
   - `{"type": "signal", "to": id, "data": {...}}` to pass an offer, answer or ICE
     candidate. It arrives as `{"type": "signal", "from": id, "data": {...}}`. Signals
     from one sender arrive in the order sent, even through another worker.
   - `{"type": "state", "muted", "deafened", "video", "screen", "cameraStream",
     "screenStream"}` when its own state changes. A stream id is a `MediaStream.id`, so the
     others can tell the camera from the screen share.
   - `{"type": "ping"}` every 15 seconds. A connection silent for 75 seconds is ended, so a
     phone that lost its network doesn't leave a frozen tile behind.
5. The server sends `{"type": "heartbeat"}` every 20 seconds. It closes the socket with
   1008 and a reason when the user joins elsewhere, their access ends, or the room closes.

The browser decides who makes the offer between two peers. The usual way is WebRTC's
"perfect negotiation": the peer with the smaller `id` is polite.

## Upgrading from 0.2

`call_participants` has two new columns. Its rows only last as long as a call, so replace the
table in a migration: run `DROP TABLE call_participants`, then `Calls::Rooms.statements()`
again. Copy the browser files again too. An app that reads `call_participants` itself should skip rows
with `transmit = 0`, the people who only watch.

## Notes

- `upgrade` answers 426 to a request that isn't a WebSocket upgrade, 403 to another site's
  origin, and 503 when the worker already holds `max_connections` sockets.
- Sends never wait on a slow client: a socket whose buffer is full is closed (see
  `websocket_try_send_text` in the websocket cut).
- A row in `call_participants` is a lease that its worker renews every 15 seconds, so the
  participants of a crashed worker disappear after 45 seconds.
- The SQL works on SQLite, PostgreSQL, MySQL and MariaDB connections.
