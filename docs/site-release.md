# Publish the website for a stable d6 release

Before tagging a stable release, review these files together in the release PR.

1. Move shipped changes from Unreleased to the versioned [changelog](../CHANGELOG.md)
   and link the release notes.
2. Update the [README](../README.md) with the main user-facing changes and
   any installation requirements.
3. Move completed work out of the [roadmap](roadmap.md) backlog and identify
   remaining work separately from released features.
4. In [Getting Started](getting-started.md), update the package examples, the version output
   and the tag that the source build clones. Then check affected guides and cut READMEs, and add the release notes to the
   [docs index](docsite.txt).

A stable tag's GitHub release workflow builds
the curated docs using the packaged Linux runtime, checks the examples and
links, and builds and tests the browser runtime from the tag. The GitHub
release waits for the resulting `site-vX.Y.Z` artifact. Release candidates
continue to use the stable public site.

After GitHub publishes the release, download its site artifact from the
successful release run:

```sh
tag=vX.Y.Z
gh run download RUN_ID --repo diamond-language/d6 --name "site-$tag" --dir build
```

In [the marketing repository](https://github.com/diamond-language/marketing),
update the homepage version, all ten package URLs (four `.rpm`s, six `.deb`s), and the tag and
libraries in the Alpine, FreeBSD and macOS steps. Copy the artifact's
`diamond.wasm` into `wasm/` and `diamond-wasm.js` into `js/`. With the d6 checkout on the
tag, run `node tools/bundle_cuts.mjs ../d6/packages` there, which gives the browser REPL the
release's cuts. Run `node --test tests/repl.test.mjs` and land the marketing PR through CI.

From the d6 checkout, with the stable tag fetched and the marketing checkout
updated to its merged main, publish with the existing site operator SSH access:

```sh
bash packaging/publish_site_release.sh deploy "build/site-release-${tag#v}" ../marketing
```

The command verifies the artifact checksums and release revisions, runs the
marketing REPL tests, previews the sync, and atomically switches to the staged
site. It checks the live homepage and Getting Started version, all ten downloads,
and the live browser loader and WebAssembly bytes. A failed smoke test restores
the previous site. On success, record the printed backup location with the
deployment in the marketing repository. The same live checks can be rerun
without changing the site:

```sh
bash packaging/publish_site_release.sh verify "build/site-release-${tag#v}"
```

## Refresh the docs between releases

A docs-only fix (a guide page, a cut README, or a cut's `##` doc comments) lands on `main`
like any other change. Cut docs need no version bump; see
[the registry release plan](registry-release-plan.md#docs-only-cut-changes). To put it on
the site before the next release, build the site from the release tag plus those commits.
`main` itself can't be used, because its docs describe features that haven't been released.

```sh
tag=vX.Y.Z
git switch -c "site-${tag#v}" "$tag"      # or update the existing branch
git cherry-pick DOCS_COMMIT...
gh release download "$tag" --repo diamond-language/d6 --pattern "d6-${tag#v}-linux-x86_64.tar.gz" --dir build
gh run download RELEASE_RUN_ID --repo diamond-language/d6 --name "site-$tag" --dir "build/site-$tag"
BROWSER_MODULE_FROM="build/site-$tag/site-release-${tag#v}" \
  bash packaging/build_site_release.sh "$tag" "build/d6-${tag#v}-linux-x86_64.tar.gz"
bash packaging/publish_site_release.sh deploy "build/site-release-${tag#v}" ../marketing
```

`build_site_release.sh` runs `tools/docs_only_change.d6` against the tag and refuses any
commit that adds more than documentation: Markdown, `docs/`, `tools/docsite/`, and cut
sources whose code is unchanged once comments are removed. Release tooling (top-level
`tools/*.d6`, `tools/lib/`, `packaging/*.sh`) is allowed too, so the branch of an older tag
can carry the current scripts. None of that builds the runtime or the browser module. The
artifact records the tag as `RUNTIME_REVISION` and the branch head as `DOCS_REVISION`, and
the deploy repeats the check before it touches the site.

The homepage keeps the release's browser runtime, so the marketing checkout needs no change.
A local build of that runtime isn't byte-identical to CI's, so `BROWSER_MODULE_FROM` points
at the release's site artifact and its `diamond.wasm` and `diamond-wasm.js` go into the
refresh artifact. The deploy compares them with the marketing checkout before switching.
Push the `site-X.Y.Z` branch so the next refresh starts from it.
