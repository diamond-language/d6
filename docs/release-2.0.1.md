# d6 2.0.1

2.0.1 fixes two ways a program could load the wrong code or none. The language and every
API are the same as in 2.0.0.

## Fixes

- **The nearer name wins.** A bare name inside a module finds a class nested in that module
  ahead of a top-level module with the same name. In 2.0.0 and earlier the top-level module
  won whenever a `.` followed, so `QueryCost.pick` inside `module GraphQL` called an
  application's own top-level `QueryCost` instead of `GraphQL::QueryCost`, and
  `Cost.new(...)` failed with "undefined module singleton function". The other pairings
  (two classes, two modules, a nested module and a top-level class) already resolved to the
  nested name. [Classes and modules](classes-and-modules.md#modules) describes the rule.
- **A cut's tool finds its sibling cuts from anywhere.** `require_cut` inside a cut also looks
  in the `cuts/` directory that cut was installed in, where facet put its dependencies. A
  tool such as `tools/cuts/deploy/bin/deploy` now runs from the repository root, not only
  from `tools/` (#745). [Packages](packages.md) lists the three places `require_cut` looks.

## Also since 2.0.0

These cut releases were published separately and need no new d6:

- **deploy 0.3.0.** `aliases` serves more host names for one site on the same certificate,
  `deploy run` runs the release's d6 on the host inside the service's sandbox, and raw nginx
  directives fill in what `deploy.toml` has no key for.
- **deploy 0.2.x.** Backups take directories such as uploads, more single-page apps can sit
  under the root, the generated systemd unit is locked down further, and a first `ship` of an
  app that already has data backs it up before switching.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v2.0.1).
