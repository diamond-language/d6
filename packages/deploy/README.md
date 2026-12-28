# deploy

Ship a d6 web app to a Linux host from one `deploy.toml`. A release is a directory built
from a commit: your app (standalone `d6 build` binaries, or the d6 runtime with your
sources), its static site and the host files generated from the config. `deploy ship` uploads it and switches to it on the host. If the new
release fails its health check, the host goes back to the previous one by itself.

The host needs systemd, nginx reading `/etc/nginx/conf.d`, certbot, `sqlite3` for backups,
and root over ssh. Each app gets:

- its own releases in `/opt/NAME/releases`, with `current` and `previous` links;
- a systemd unit with a dynamic user, owning only its state directory `/var/lib/NAME` and
  its log directory `/var/log/NAME`;
- an nginx site with a Let's Encrypt certificate;
- nightly backups of its SQLite databases and any directories you list, in `/var/backups/NAME`.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add deploy
facet install
```

The command is `cuts/deploy/bin/deploy`. Set `DIAMOND_BIN` if `d6` is not on `PATH`.

## Deploying

```sh
cuts/deploy/bin/deploy build ../releases/shop-1 --runtime ~/d6-release
cuts/deploy/bin/deploy ship ../releases/shop-1
```

`build` uses the committed `HEAD`, which must be on the main branch unless you pass
`--allow-unmerged`. It does these steps in order:

1. Checks the runtime tarball or the `[binary]` package against the `SHA256SUMS` in the
   `--runtime` directory. Those are the files a d6 release attaches; `packaging/ci.sh tar`
   makes a tarball for a main build.
2. Exports the commit to a temporary directory. Runs each build step there, with the
   release's `d6` and `facet` first on `PATH` when there is a runtime tarball.
3. Copies the listed paths into the release, builds the `[binary]` programs, and writes
   `deploy/` and a `SHA256SUMS`.

`ship` uploads the release and runs its `deploy/host.sh install` as root. The install:

1. Checks the host before changing anything: nginx, certbot, the ACME webroot, secrets,
   a free port, and DNS (when there is no certificate yet). Each secret, and
   `/etc/NAME/NAME.env` when it exists, must be owned by root and neither readable nor
   writable by others, nor writable by its group (`chmod 600` does it).
2. Backs up the databases, then installs the release and its units.
3. Switches `current` and restarts the service.
4. Waits up to 30 seconds for the health check to pass. If it never does, it puts the
   previous release and units back.

Only once the service is healthy does `ship` touch the outside: it gets a certificate if
there is none, then installs the nginx site. If `nginx -t` refuses the site, the old one
stays. Last, `ship` requests each `[[check]]` over HTTPS from your machine.

| Command | What it does |
|---|---|
| `deploy rollback` | Switches back to the previous release and its units. Databases are left as they are: restore a backup by hand if a migration needs undoing. |
| `deploy status` | Shows the current and previous releases, whether the service is running, its memory, the newest backup and when the certificate expires. |
| `deploy backup` | Backs up the databases now. |
| `deploy check` | Runs the `[[check]]` list again. |
| `deploy render DIR` | Writes the generated unit, nginx site and settings to `DIR`, so you can review them. |
| `deploy run [NAME=value...] ARGS...` | Runs the current release's `d6` with `ARGS` (in a `[binary]` release, the program the first of `ARGS` names, such as `bin/backup`), after setting any leading `NAME=value` variables, on the host as the service runs: its user, state, settings, credentials and sandbox (so `/tmp` is private). Use it for operator scripts in the release; a plain shell can't reach a dynamic user's state. Exits with the script's status. |

## Monitoring

A service that sends its numbers with an [OpenTelemetry](https://opentelemetry.io) library, such as the
[`opentelemetry`](https://github.com/diamond-language/d6/tree/main/packages/opentelemetry) cut, gets two things without any code:

- **Versions.** The unit sets `OTEL_RESOURCE_ATTRIBUTES` with `service.version`, the full commit, and
  `process.runtime.version`, the full d6 version, such as `3.0.0-rc2`. Everything the service sends carries them, so
  you can compare one release with the next.
- **Deploys.** `ship` and `rollback` send a trace named after them, also when they fail. It has the versions, a
  `deployment.status` of `succeeded` or `failed`, and a step for the upload, the backup, the install and the rest, each with its time.

The host sends the trace, with the `OTEL_EXPORTER_OTLP_*` settings in `/etc/NAME/NAME.env` or `[service.env]`, so the
service's key stays there. Without an address nothing is sent. If the monitoring service can't be reached, the deploy
says so and still counts.

## deploy.toml

```toml
name = "shop"                 # unit, user and directory name
host = "root@example.com"     # ssh destination
domain = "shop.example.com"
aliases = ["shop.example.org"]  # optional: more names served the same, on the same certificate
port = 18300                  # the service listens on 127.0.0.1:port

[binary]                      # or [runtime] archive = "d6-2.1.0-linux-x86_64.tar.gz"
package = "d6-lang_2.1.0-1_amd64.deb"
image = "docker.io/library/ubuntu:26.04"

[binary.programs]             # release path = entry file in the exported commit
server = "backend/main.d6"

[build]
steps = [
  "cd backend && facet install && bash test.sh",
  "cd frontend && npm ci && npm run build",
]

[build.env]
VITE_PUBLIC_URL = "https://{domain}"

[build.copy]                  # release path = path in the exported commit
site = "frontend/dist"

[service]
exec = "server"               # or command = "main.d6", run by the release's d6
memory = "192M"
health = "/health"

[service.env]
PORT = "{port}"
DATABASE = "{state}/shop.sqlite3"

[service.credentials]
resend-api-key = "{config}/resend-api-key"

[web]
root = "site"                 # served as a single-page app

[[web.proxy]]
location = "= /graphql"
body_limit = "2M"

[[web.proxy]]
location = "= /live"
websocket = true

[backup]
sqlite = ["{state}/shop.sqlite3"]

[[check]]
path = "/"
contains = '<div id="root">'

[[check]]
path = "/graphql"
post = '{"query":"{ __typename }"}'
contains = '"Query"'
```

Strings in `[build.env]`, `[service.env]`, `[service.credentials]` and `[backup]` can use
these placeholders:

| Placeholder | Value |
|---|---|
| `{name}` | `name` |
| `{domain}` | `domain` |
| `{port}` | `port` |
| `{state}` | `/var/lib/NAME` |
| `{current}` | `/opt/NAME/current` |
| `{config}` | `/etc/NAME` |

Each table and its keys:

- Top level
  - `acme_webroot` is the directory certbot's webroot challenge uses. The default is
    `/var/www/letsencrypt`.
  - `aliases` are more host names for the same site. They are served, not redirected, so a
    client that won't follow a redirect still works. A new certificate covers them all.
    An existing certificate must already cover them: `ship` stops before switching if it
    doesn't, and expanding it is up to you.
- `[runtime]`
  - `archive` names the d6 runtime tarball (`d6-VERSION-linux-ARCH.tar.gz`) to put in the
    release, for a `command` service. `--archive` on the command line overrides it. An
    `exec` service needs none: `[binary]` builds its programs, or a build step puts one in the
    release (then `build` needs no `--runtime` either).
- `[binary]` builds standalone programs with `d6 build`, so the host needs no d6 and the
  release carries none of your sources:
  - `package` is the d6 release's `.deb` for the host's distribution, such as
    `d6-lang_2.1.0-1_amd64.deb` (Ubuntu 26.04) or `d6-lang_2.1.0-1.debian13_amd64.deb`. It is
    checked against the `SHA256SUMS` in the `--runtime` directory.
  - `image` is a container image of the host's distribution, such as
    `docker.io/library/ubuntu:26.04`. A binary links the build machine's shared libraries, so
    building on the same distribution is what makes it run on the host.
  - `programs` maps release paths to `.d6` entry files in the export, built after the build
    steps (so cuts `facet install` fetched are there): `server = "backend/main.d6"`.
  - `tools` copies programs the package ships into the release, such as
    `"bin/facet" = "facet"`.
  - The build runs in `podman` (`DEPLOY_CONTAINER=docker` picks docker), installs the
    package, and runs each built program with `--version` before copying it out. A d6 of
    2.3.0 or newer needs nothing else; for an older one, the build also installs the
    libraries `d6 build` links against. `RUNTIME` records the d6 version and the package's
    SHA-256. Start the service with `exec`, and point anything that ran a d6 script at a
    program instead, such as `MAIL_COMMAND = "{current}/bin/sendmail -i -t"`.
- `[build]`
  - `steps` are shell commands, run with `bash -euo pipefail` in the exported commit.
    `$DEPLOY_RELEASE` names the release directory being built, `$DEPLOY_REVISION` the
    commit and `$DEPLOY_REPOSITORY` its repository, for a step that needs the history, such
    as one that hands the commit to a build machine.
  - `copy` maps release paths to paths in the export. `runtime`, `deploy`, `REVISION`,
    `RUNTIME` and `SHA256SUMS` are taken. It may be empty in a `[binary]` release.
  - `remove` deletes paths from the release after copying, such as tests.
- `[service]`
  - Give exactly one of `command` (d6 arguments, run by the release's `d6`) or `exec` (a
    program in the release, such as a `d6 build` binary).
  - `directory` is the working directory within the release. The default is the release root.
  - `memory` is the hard limit. The default is `256M`; systemd starts reclaiming at two
    thirds of it.
  - `health` is a path that must answer 2xx on the loopback port after a restart.
  - `env` sets environment variables. `DIAMOND_NO_CACHE=1` is always set.
  - The unit runs as a dynamic user (systemd uses an existing system user of the same name
    instead). The file system is read-only apart from its state and log
    directories; there are no
    device nodes but the null, zero and random ones, no kernel tuning, modules or cgroup
    changes, and sockets only for local and IP traffic. Code may still be written and run,
    as the JIT needs.
  - Log files go in `/var/log/NAME`, which only root and the service can read. Each release
    links to it as `log`, beside the `exec` program (or in `directory` for a `command`), so an
    app that logs with the `logger` cut's `Logger.app` writes `log/production.log` there and
    the file outlives the release. `logrotate` starts a new file each day and keeps two weeks.
    It also starts one past 50 MB, but only looks when it runs, so make `logrotate.timer` hourly on a busy host.
    What the service prints still goes to the journal (`journalctl -u NAME`).
  - `credentials` maps systemd credential names to root-owned files. The service reads
    them from `$CREDENTIALS_DIRECTORY`; the `resend` cut's sendmail reads
    `resend-api-key` this way.
  - Secrets that don't fit a credential go in `/etc/NAME/NAME.env`, which the unit loads
    if it exists.
- `[web]`
  - `root` is the static site directory within the release. With `spa` (on by default
    when there is a root), unknown paths get `index.html`, and `/assets/` is cached for
    good.
  - `spa_paths` lists more single-page apps under the root, such as `["/developer"]`:
    paths below `/developer/` get `developer/index.html`, `/developer` redirects to
    `/developer/`, and `/developer/assets/` is cached for good.
  - `headers` are added to every answer. The defaults are
    `X-Content-Type-Options: nosniff` and `Referrer-Policy: strict-origin-when-cross-origin`.
  - `nginx_http` and `nginx_server` are raw nginx directives for what these keys don't
    cover, such as `limit_req_zone`, a `log_format`, an `access_log` or client timeouts.
    `nginx_http` goes before the server blocks (http context), `nginx_server` inside the
    HTTPS server block. Write them as `'''` strings; their shared indent is removed.
    `nginx -t` checks the site on the host before it replaces the old one.
- `[[web.proxy]]` sends an nginx `location` to the service.
  - `location` is a path, optionally after `= ` (exact) or `^~ ` (prefix).
  - `body_limit` defaults to `1M`.
  - `timeout` is in seconds. The default is 60.
  - `websocket` passes the upgrade headers.
  - The service gets the time nginx passed the request on in `X-Request-Start`, so it can tell how
    long the request waited (the `opentelemetry` cut reports it).
  - `nginx` holds raw directives for this location, such as `limit_req zone=reads burst=40;`.
- `[backup]`
  - `sqlite` lists the databases to back up before every switch and nightly. Each backup
    is checked with `PRAGMA integrity_check`, then gzipped.
  - `directories` lists directories to copy into each backup beside the databases, such as
    uploaded files. They are full copies, never hard links, so a backup can't change when a
    file is rewritten in place. A database and a directory can't share a name.
  - `keep` is how many backups stay. The default is 14. Only the backups the cut made are
    counted and removed: other files and directories in `/var/backups/NAME` are left alone.
  - `daily` turns the nightly timer off when set to false.
- `[telemetry]` says how deploys are reported, if the service has a monitoring service.
  - `service` is the name the service reports under. The default is `name`.
  - `environment` is the default `production`, or another name.
- `[[check]]` takes a `path`, an optional `post` JSON body, an expected `status` (default
  200) and text the answer must contain. A `post` body may not start with `@`, which curl
  would read as a file name.

An unknown key is an error, so a misspelt setting can't be silently ignored. Every
value that ends up in a unit file or the nginx site (all but the raw `nginx` snippets and
the build steps) must be one line, without control characters.
