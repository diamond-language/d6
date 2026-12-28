# window

Desktop windows showing a web page that can call d6 functions. Build the
interface in HTML, CSS and JavaScript; the page calls into d6 with
`d6.call(...)`, and d6 talks back with `emit`. Needs d6 2.4.0 or later and the
`d6-window` helper (see [The helper](#the-helper)), which runs on Linux for now.

<!-- doc-check: skip -->
```ruby
require_cut "window"

def greet(name) = "Hello, #{name}!"

page = "<input id=name value=Ada> <button id=go>Greet</button> <p id=out></p>
<script>
  go.onclick = async () => { out.textContent = await d6.call('greet', name.value) }
</script>"

window = Window.new("Greeter", width: 480, height: 240)
window.bind("greet", greet)
window.load_html(page)
window.run()
```

`example/notes.d6` is a small notes app: the page in `example/notes.html`
is the interface, and d6 keeps the notes in a JSON file.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add window
facet install
```

This installs the cut into `cuts/window/`; load it with `require_cut "window"`.

## The helper

The window itself is drawn by `d6-window`, a small program built on GTK 4 and
WebKitGTK 6.0. The cut starts it and talks to it over pipes, so your program
keeps its own thread and d6 links no GUI libraries.

Installed from a `.deb` or `.rpm`, d6 has a companion package from the same
[release](https://github.com/diamond-language/d6/releases): install
`d6-lang-window` beside `d6-lang`, and the helper is in `/usr/bin`.

Otherwise, build it from a d6 checkout. It needs the WebKitGTK headers (Fedora:
`webkitgtk6.0-devel`; Debian and Ubuntu: `libwebkitgtk-6.0-dev`):

```sh
make window                              # builds build/d6-window
make install PREFIX=$HOME/.local         # installs it beside d6, if built
```

The cut looks for the helper in this order: `helper:` given to `Window.new`,
the `D6_WINDOW` environment variable, the directory the running `d6` is in,
then `PATH`. Without one, `run` raises `WindowError`.

## The page side

Every page shown in the window gets `window.d6`:

- `d6.call(name, ...args)` calls the d6 function bound to `name` and returns a
  Promise of its result. When the function raises, the Promise rejects with an
  `Error` carrying the message.
- `d6.on(name, listener)` runs `listener(data)` each time d6 calls
  `window.emit(name, data)`.

Arguments and results travel as JSON: `nil`, Bools, numbers, Strings, Arrays,
and Hashes with String keys. A result that can't be sent rejects the Promise.

Only the app's own pages can call d6: the origin of the URL given to
`load_url`, or of `base:` for `load_html`. Clicking a link to anywhere else
opens it in the system browser. A page shown in a frame can't call d6, whoever
it belongs to.

## Window

- `Window.new(title = "d6", width: 800, height: 600, helper: nil)` makes a
  window. It appears when a page is loaded.
- `bind(name, handler)` lets the page call `handler` as `d6.call(name, ...)`.
- `load_html(html, base: nil)` shows `html`; relative URLs resolve against
  `base`.
- `load_url(url)` shows a page, such as your app's own server on
  `http://127.0.0.1:PORT/` or a `file://` path.
- `emit(name, data = nil)` sends `data` to the page's `d6.on(name, ...)`
  listeners.
- `eval(js)` runs JavaScript in the page without waiting for it.
- `on_load(handler)` calls `handler(url)` each time a page finishes loading.
- `title = "..."` changes the title; `devtools` turns on the web inspector.
- `run` handles calls and events until the window closes. `close` closes it,
  and `closed?` says whether it has closed.
- `Window.wait_for_port(port, timeout = 5.0)` waits until a server listens on
  `port` at 127.0.0.1, and returns whether one did in time.
- `pump(timeout_ms)` and `output` are for programs that run their own
  `IO.poll` loop: when `output` is readable, `pump(0)` handles what arrived. It
  returns `false` once the window has closed.

Handlers run on your program's thread, one at a time, while `run` or `pump`
is handling events, so the page waits on a slow handler.

## An app with its own server

An existing web app can run in a window unchanged: serve it on a local port in
a thread, wait for it to listen, and point the window at it. The thread's
function has to be a top-level `def` that captures no local variables.

<!-- doc-check: skip -->
```ruby
require_cut "gremlin"
require_cut "window"

PORT = 48123

def handler(request, context)
  [200, {"Content-Type": "text/html"}, "<h1>Hello from gremlin</h1>"]
end

def serve()
  gremlin_serve(PORT, handler, host: "127.0.0.1")
end

Thread.new(serve)
Window.wait_for_port(PORT)
window = Window.new("My app")
window.load_url("http://127.0.0.1:#{PORT}/")
window.run()
exit(0)
```

## Testing

`bash test.sh` checks the cut against a stand-in for the helper, so it needs no
desktop.

From a d6 checkout, `make test-window-desktop` opens a real window with the
helper and checks calls both ways; CI runs it on a virtual X server
(`xvfb-run`).
