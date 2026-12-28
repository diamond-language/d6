# Architecture

The language, and the five apps that run on it. `index.html` shows the same figures on one page. They are drawn by `build.d6` from `figures.d6`; change those, not the SVGs.

## The language

### From source to a running program

![From source to a running program](svg/running.svg)

d6 joins a program's files, compiles them straight to bytecode unless a cached copy matches, and runs that. d6 build, the editor tools and the REPL use the same compiler.

### Inside the runtime

![Inside the runtime](svg/runtime.svg)

Each thread is a whole VM with its own heap, so threads never share objects. Values cross between them as copies; only a Channel is shared.

### How a package gets from its author to your project

![How a package gets from its author to your project](svg/registry.svg)

A published version of a cut never changes, and the lock file records its digest, so everyone installs the same bytes.

## The apps

### The server in production

![The server in production](svg/production.svg)

Everything runs on one small server: one CPU and 1 GB of memory. nginx is the only way in to the apps, and each app is one process with its own SQLite database.

### The cuts under the five apps

![The cuts under the five apps](svg/cuts.svg)

graphql_server gathers what every app needs around its API. An arrow means the upper cut requires the lower one.

### One GraphQL request

![One GraphQL request](svg/request.svg)

All five apps share this path. The cheapest checks come first, so a refused request costs little, and sending mail never holds one up.

### Live updates and calls

![Live updates and calls](svg/live.svg)

Workers share nothing but the database. A change is saved there, each worker notices it on its next tick, and browsers are told to fetch what's new. Sound and pictures skip the app entirely.

### From a commit to the live site

![From a commit to the live site](svg/deploying.svg)

A release is built from a commit and never changed on the server. If the new one isn't healthy within 30 seconds, the old one comes back by itself.
