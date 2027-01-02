# cuts.rolld6.codes production record

The public registry is live at **https://cuts.rolld6.codes** (launched 2026-09-23 under its former address, which still answers through the same nginx server block so existing Cutfiles and lockfiles keep installing; the certificate covers both names).
The corrected A record is **142.93.192.149**. External health and catalog
requests succeeded. Since 2026-09-25 nginx terminates TLS with certbot
certificates (see "Proxy and certificates" below); Caddy was retired.
Published http 0.2.17 (`a8780c36ffb15a7c`), websocket 0.2.11 (`875c844319edcd89`), cookies 0.2.12
(`ea937a55c20f5b5b`), rack 0.4.1 (`48a14842116b42a8`), heimdall 0.3.4 (`bae55b899bc236aa`) and postgresql
1.2.0 (`e42e3244a502085e`) on 2027-01-02 from `2d4fe45a` (security fixes, #888). The pre-publication snapshot is
`~/diamond-registry-backups/cutbackup-2027-01-02-071007-pre-http-websocket-cookies-rack-heimdall-postgresql/snapshot`.
All 46 public cuts resolved, matched their digests, loaded and reinstalled with the same lock. Credential 136
was revoked.

Published http 0.2.16 (`8922899187cdba09`), graphql 0.4.6 (`703da3006b6c33bf`), heimdall 0.3.3
(`6574c1f68851857a`) and stealth 0.1.2 (`f3cf1c820effd174`) on 2027-01-02 from `7bc0ba4b` (security fixes,
#886). The pre-publication snapshot is
`~/diamond-registry-backups/cutbackup-2027-01-02-043047-pre-http-graphql-heimdall-stealth/snapshot`. All 46
public cuts resolved, matched their digests, loaded and reinstalled with the same lock. Credential 135 was
revoked.

Published sqlite3 1.1.1 (`8c336353c9cca250`) on 2026-12-27 from `78fa7a7e` (#860). The pre-publication
snapshot is `~/diamond-registry-backups/cutbackup-2026-12-27-123027-pre-sqlite3/snapshot`. All 43 public
cuts resolved, matched their digests, loaded and reinstalled with the same lock. Credential 129 was
revoked.

Published presence 0.1.0 (`8db5a26b70661dde`) on 2026-12-21 at 19:13 UTC from `da30e3cb` (#816).
The pre-publication backup `~/diamond-registry-backups/20261221-pre-presence-816/snapshot` passed
a scratch restore. All 35 cuts resolved, matched their digests, loaded and reinstalled with the
same lock. Credential 95 was revoked and its local file deleted.

Published on 2026-12-21 at 18:06 UTC from `96a3fb0a` (#815) after restoring the verified
snapshot `~/diamond-registry-backups/20261221-pre-calls-815/snapshot` in a scratch directory.
The trimmed seed contained websocket 0.2.10 (`cfe5ed1dcd6a6ea3`) and calls 0.1.0
(`737351a6b3d53ff7`). All 34 public cuts resolved, matched their digests, loaded and
reinstalled with the same lock. Credential 94 was revoked and its local file deleted.


Runtime: none on the host. Since 2026-12-31 08:08 UTC the release is built from
`d6-lang_2.6.4-1_amd64.deb` (sha256 `b4035f0c61eb798590bdbfaea60df1db86d6c47d8bf38926b548f446ab3f0417`), which fixes a
read of freed memory in `JSON.parse`, at `ce1b5a64` (#877) on the `2.6` branch, in
`/opt/diamond-registry/releases/ce1b5a648a59-*`. The ship followed a verified snapshot
(`~/diamond-registry-backups/ship-2.6.4/cutbackup-2026-12-31-080801-pre-ship`); the cut backed up the host data
(`20261231T080828Z-before-ce1b5a648a59`). It came up healthy at 26 MB resident, the outside checks passed, and
`verify_registry_launch.d6` from `main` passed for all 46 public cuts.

Previously, from 2026-12-27 10:57 UTC, the release was built from
`d6-lang_2.6.1-1_amd64.deb` (sha256 `8c72371d3891f825f0170b2cfaf583fbc7c86bf58a27a796c5e7a356cb5316ab`)
at `6bec2e95` (#858) on the `2.6` branch, in `/opt/diamond-registry/releases/6bec2e959018-*`. The ship followed a
verified snapshot (`~/diamond-registry-backups/cutbackup-2026-12-27-105658-pre-ship`); the cut backed up the host data
(`20261227T105722Z-before-6bec2e959018`). It came up healthy at 23 MB resident and the outside checks passed.

While the registry runs d6 2.x, ship it from a clone of the `2.6` branch, because the cuts on `main` need d6 3.0. In that
clone, run `git remote set-head origin 2.6` so the deploy cut checks for merged code there, and
`tools/install_local_cuts.sh .` so the snapshot check can load `sqlite3`. The ship's last step then stops at "locked archive
differs from inventory", since that branch's `launch-cuts.json` is older than the published cuts. Run
`tools/verify_registry_launch.d6` from `main` instead: all 43 public cuts passed.

Previously, from 2026-12-25 05:00 UTC, the release was standalone `d6 build` programs
(`bin/registry`, `bin/credentials`, `bin/backup`, `bin/scrub`) plus `bin/facet`, built by the deploy cut's
`[binary]` from `d6-lang_2.6.0-1_amd64.deb` (sha256 `3fed68c73e67d8fb98b1a3a95ba62caea13cd93652fef998b157514b1f3831f6`)
in `ubuntu:26.04`, from main `1a26358b` (#839), in `/opt/diamond-registry/releases/1a26358bebe1-*`. The ship
followed a verified snapshot (`~/diamond-registry-backups/cutbackup-2026-12-25-050012-pre-ship`); the cut backed
up the host data (`20261225T050049Z-before-1a26358bebe1`). It came up healthy at 24 MB resident, the outside
checks passed, and `verify_registry_launch.d6` passed for all 39 public cuts and both FFI cuts. Summit, Pheint,
Goblin and Skindicate 4 moved to the same package on the same day.

Previously, from 2026-12-21 05:06 UTC, the release was standalone `d6 build` programs
(`bin/registry`, `bin/credentials`, `bin/backup`, `bin/scrub`) plus `bin/facet`, built by deploy 0.5.1's
`[binary]` from `d6-lang_2.5.2-1_amd64.deb` (sha256 `ace40b72165926f988f3c10f815c8c593030ea4fc4b5accf332483e9fca3bb00`)
in `ubuntu:26.04`, from main `146e4812` (#814), in `/opt/diamond-registry/releases/146e481204a3-*`. The ship
followed a verified snapshot (`~/diamond-registry-backups/cutbackup-2026-12-21-050525-pre-ship`); the cut backed
up the host data (`20261221T050603Z-before-146e481204a3`). It came up healthy at 23 MB resident, the outside
checks passed, and `verify_registry_launch.d6` passed for all 33 public cuts and both FFI cuts. Pheint,
Skindicate 4, Goblin and Summit moved to the same package on 2026-12-21.

Previously, from 2026-12-19 18:40 UTC: the same 2.5.0 build of
main `cb8efabd` (#796: the catalog's install commands always name https://cuts.rolld6.codes), in
`/opt/diamond-registry/releases/cb8efabd67f7-*`, shipped after a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-19-184008-pre-ship`); the cut backed up the host data
(`20261219T184040Z-before-cb8efabd67f7`). It came up healthy at 23 MB resident, the outside checks
passed, `verify_registry_launch.d6` passed for all 33 public cuts, and both cuts.rolld6.codes and
cuts.dilang.tech serve the pinned `catalog.js` and `cut.js`.

Previously, from 2026-12-19 17:26 UTC: the release is standalone `d6 build` programs
(`bin/registry`, `bin/credentials`, `bin/backup`, `bin/scrub`) built by deploy 0.5.1's `[binary]` from
`d6-lang_2.5.0-1_amd64.deb` (sha256 `abe718f9ebb580cc9cf1e407ea3019b321e2d683b3680f6cac626be3c201c185`) in
`ubuntu:26.04`, plus `bin/facet` from the same package, which accepts the `experimental` and
`requires` Cutfile keys. App and cuts (including `registry` 0.4.0) from main `c640bcd4` (#794), in
`/opt/diamond-registry/releases/c640bcd4196a-*`. The ship followed a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-19-172608-pre-ship`); the cut backed up the host data
(`20261219T172637Z-before-c640bcd4196a`). It came up healthy at 23 MB resident, the outside checks
passed, and `verify_registry_launch.d6` passed for all 33 public cuts. The release was built with
`FACET_BIN=build/facet`: `assemble.sh` otherwise takes the `facet` on `PATH`, and one older than
2.5.0 rejects the `experimental` key in `packages/gtk4`.
Operator programs run as `tools/deploy_registry.sh run REGISTRY_OPERATOR=you bin/credentials ...`.

Previously, from 2026-12-14 00:03 UTC: d6 2.4.0. The release was standalone `d6 build` programs
(`bin/registry`, `bin/credentials`, `bin/backup`, `bin/scrub`) built by deploy 0.5.1's `[binary]` from
`d6-lang_2.4.0-1_amd64.deb` (sha256 `5ffdb0785c0602e833b64fc3738a8c8ed4c7fb865aecb8287f6f5a19166562c3`) in
`ubuntu:26.04`, plus `bin/facet` from the same package. App and cuts from main `57b4d5ef` (#783), in
`/opt/diamond-registry/releases/57b4d5ef8b56-*`. The ship followed a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-13-235654-pre-ship`); the cut backed up the host data
(`20261214T000351Z-before-57b4d5ef8b56`). It came up healthy at 23 MB resident, the outside checks
passed, and `verify_registry_launch.d6` passed for all 32 public cuts.

Previously, from 2026-12-11 20:59 UTC: d6 2.3.0. The release was standalone `d6 build` programs
(`bin/registry`, `bin/credentials`, `bin/backup`, `bin/scrub`) built by deploy 0.5.1's `[binary]` from
`d6-lang_2.3.0-1_amd64.deb` (sha256 `a0f9dae3f5fdf6ced04c1e50e8b3557063d19c7e5e0478ad840878879a287279`) in
`ubuntu:26.04`, each appended to a copy of d6 (no compiler in the build container), plus `bin/facet`
from the same package. App and cuts from main `add9d30d` (#772), in
`/opt/diamond-registry/releases/add9d30d92be-*`. The ship followed a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-11-205511-pre-ship`); the cut backed up the host data
(`20261211T205931Z-before-add9d30d92be`). It came up healthy at 23 MB resident, the outside checks
passed, and `verify_registry_launch.d6` passed for all 32 public cuts.

Previously, from 2026-12-10 02:04 UTC: d6 2.1.0. The release was standalone `d6 build` programs
(#762): `bin/registry` (the server), `bin/credentials`, `bin/backup` and `bin/scrub`, built by deploy
0.5.0's `[binary]` from `d6-lang_2.1.0-1_amd64.deb` (sha256
`af73d9b005376951958126783bcc3dcc754e90cbe00cef86e7c7e779303f1c46`) in `ubuntu:26.04`, plus
`bin/facet` from the same package as the archive verifier. App and cuts from main `89186d69`, in
`/opt/diamond-registry/releases/89186d6920d3-*`. The ship followed a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-10-020232-pre-ship-binary`); the cut backed up the
host data (`20261210T020419Z-before-89186d6920d3`). It came up healthy at 22 MB resident, the outside
checks passed, and `verify_registry_launch.d6` passed for all 32 public cuts. Afterwards
`fetch_registry_backup.sh` took a verified snapshot through the release's `bin/backup`
(`cutbackup-2026-12-10-020445-post-ship-binary`), and `deploy run bin/credentials list` worked.

Before that: d6 main `f9aea004` (2.1.0-dev), the soak before 2.1.0. The tarball is
`packaging/ci.sh tar` from that commit (`d6-2.1.0-dev-linux-x86_64.tar.gz`, sha256
`c7e49f8b9821c3595bd9f3bef1b1b2e6e2cd3c2c6c6649c730be1e6583bca3fc`, smoke-tested in the build),
and the app and cuts come from the same commit. Deployed 2026-12-09 17:33 UTC into
`/opt/diamond-registry/releases/f9aea0044094-20261209T173346Z`. `tools/deploy_registry.sh ship` took a
verified snapshot (`~/diamond-registry-backups/cutbackup-2026-12-09-172955-pre-ship/snapshot`), and the
cut backed up the host data (`20261209T173346Z-before-f9aea0044094`). It came up healthy at 31 MB
resident. The outside checks passed, and `verify_registry_launch.d6` resolved, digest-checked and
reinstalled all 32 public cuts.

Before that: the d6 2.0.0 release tarball (`d6-2.0.0-linux-x86_64.tar.gz`, sha256
`cb8f3fcea7143dc546d47483e01863f0e156236c1c8b8ac672a6d4bb805ef412`, GitHub's asset digest),
app and cuts from main `ff3c80c2f44e`, deployed 2026-12-05 17:56 UTC with the deploy cut
(#748; `applications/registry/deploy.toml`) into
`/opt/diamond-registry/releases/ff3c80c2f44e-20261205T175633Z`. This was the move from the
VM bundle to the cut. Before the switch:
- `tools/deploy_registry.sh ship` took a verified offline snapshot
  (`~/diamond-registry-backups/cutbackup-2026-12-05-175507-pre-ship/snapshot`);
- the old unit, `/etc/diamond-registry.env` and the nginx site were copied to
  `/var/backups/diamond-registry/config-pre-deploy-cut`;
- the cut backed up the data on the host (`20261205T175633Z-before-ff3c80c2f44e`:
  `registry.db` integrity `ok`, 329 releases, all 19 MB of blobs).

The generated nginx site keeps the old one's rate limits, URL-free JSON access log, timeouts
and proxy settings, with cuts.dilang.tech as an alias; it passed `nginx -t` on the host
beforehand. After the switch:
- both names answered `/health`;
- a burst of 80 reads drew 35 429s (and one 502, from the app's own 8-connection cap);
- the outside checks and `verify_registry_launch.d6` (all 32 public cuts) passed, at 31 MB
  resident;
- `tools/deploy_registry.sh run REGISTRY_OPERATOR=... credentials.d6 list` read the database
  from inside the service's sandbox.

The service now runs as the `diamond-registry` user through `DynamicUser`, so systemd moved
its state to `/var/lib/private/diamond-registry` behind the old path. Rehearsed beforehand: the
release ran on its bundled d6 against a fresh snapshot and accepted a publish into that copy.

Rollback: the old bundle release `c09997c5…` is the cut's `previous`, but it has no units
from the cut, so `deploy rollback` can't restore it. To go back, restore the three files from
`config-pre-deploy-cut`, point `current` at the old release, move the state back from
`/var/lib/private/diamond-registry` to `/var/lib/diamond-registry` (owner `diamond-registry`,
mode 0710), and restart. `/etc/diamond-registry.env` is no longer read; the settings are in
`deploy.toml`'s `[service.env]`.

Previous runtime revision: `c09997c54d388f1febdabb5ee860450d9a28f234` (d6 main, deployed
2026-12-04 07:10 UTC: the `acf978ea` soak runtime plus the function-record memory work, #728
and #729, for a final soak before 1.9.0). The upgrade check said OPTIONAL (runtime only), so
`tools/deploy_registry.sh --force --revision=c09997c5` built the bundle in the Ubuntu 26.04
build VM, where the registry HTTPS publish/install, monitoring, administration, and restore
tests passed. The running binary matched SHA-256
`943d234b6f6ff82f579370ee5b53440719bc117177c69bde345ca68a1a4424c8` with `DIAMOND_JIT=1`, at
32 MB resident. Public health passed. The script's launch verification failed only because the
inventory lists `deploy` 0.1.0, which waits for the 1.9.0 release to be published; run against
the inventory without it, all 31 published cuts resolved, digest-checked, loaded, and
reinstalled from an unchanged lockfile. The verified pre-upgrade snapshot is
`~/diamond-registry-backups/cutbackup-2026-12-03-230704-pre-c09997c5/snapshot`.

Earlier runtime revision: `acf978ea2d2bdc11d9bd6d0bda65fd76ffc64c80` (d6 main, deployed
2026-12-03 02:23 UTC for an overnight soak before 1.9.0). `tools/deploy_registry.sh
--revision=acf978ea` built the bundle in the Ubuntu 26.04 build VM. The running binary
matched SHA-256 `40e1967149e0a867a3195259bd10c14e0aee7f58fcfd2ff9952f033007544036` with
`DIAMOND_JIT=1`. Public health passed, and all 31 cuts resolved, digest-checked, loaded, and
reinstalled from an unchanged lockfile. The verified pre-upgrade snapshot is
`~/diamond-registry-backups/cutbackup-2026-12-02-182018-pre-acf978ea/snapshot`.

Previous runtime revision: `abde27dd67ad3d2e3535c99be763a6515b3e9530` (tag
`v1.8.0`, deployed 2026-11-29 18:24 UTC). The Ubuntu 26.04 build VM passed the
registry HTTPS publish/install, monitoring, administration, and restore checks.
The running binary matched SHA-256
`f379d523e8a8921bb7423af5b7b02bd41c03d8b0e0fe5f06a6ad8a68217ffcbb`
with `DIAMOND_JIT=1`. Public health passed, and all 29 cuts resolved,
digest-checked, loaded, and reinstalled from an unchanged lockfile.
The verified pre-upgrade snapshot is
`~/diamond-registry-backups/cutbackup-2026-11-29-102225-pre-abde27dd/snapshot`.

Previous runtime revision: `ac3afb8e26b7a4f81ee9c1f88161fc1fa283020c` (tag
`v1.7.0`, deployed 2026-11-26 UTC). The Ubuntu 26.04 build VM passed the
registry publish/install, monitoring, administration, restore, and seed checks.
The running binary matched SHA-256
`f89b817ac8537bf73e33e9bb412a54b039d179acece50403a26d0ec4c6078ae1`
with `DIAMOND_JIT=1`. Public health passed, and all 27 cuts resolved,
digest-checked, loaded, and reinstalled from an unchanged lockfile.
The verified pre-upgrade snapshot is
`~/diamond-registry-backups/1.7.0/cutbackup-2026-11-26-073944-pre-ac3afb8e/snapshot`.

Previous runtime revision: `0c749ac3ae373bb533f708eafae1b5072e1c338d` (tag
`v1.6.1` on the `1.6` maintenance branch, deployed 2026-11-25 02:17 UTC).
The registry VM recipe ran on [Ubuntu CI](https://github.com/diamond-language/d6/actions/runs/45531243828).
The deployment verified the public inventory before using the stock upgrade
script. The running binary matched SHA-256
`a3340d44103bbe58309f1437f033e71532a35b169252fbf0406fa9d77649393e`
with `DIAMOND_JIT=1`. After the upgrade, health passed and all 27 public cuts
resolved, digest-checked, loaded, and reinstalled from an unchanged lockfile.
The verified pre-upgrade snapshot is
`~/diamond-registry-backups/1.6.1/cutbackup-2026-11-24-181631-pre-0c749ac3/snapshot`.

Previous runtime revision: `62d13ad786b51d0542e7ad566c54fca63dd7c9a2` (tag
`v1.6.0-rc2` on `main`, deployed 2026-11-24 04:51 UTC by
`tools/deploy_registry.sh --revision=v1.6.0-rc2` after a dry run).
The running binary matched SHA-256
`d2e1148f6cac155c3f0610d6ffe5b671cbdb672617a96efc2a7af4db66c34595`
with `DIAMOND_JIT=1`. Health passed and all 27 public cuts resolved,
digest-checked, loaded, and reinstalled from an unchanged lockfile.
The verified pre-upgrade snapshot is
`~/diamond-registry-backups/1.6.0-rc2/cutbackup-2026-11-23-205110-pre-62d13ad7/snapshot`.

Previous runtime revision: `189b9974c4257665a6d6de5f736ee82aa0bee692` (tag v1.4.0 on `main`, deployed
2026-11-22 UTC (08:24) with `tools/deploy_registry.sh --no-verify --revision=v1.4.0` after its dry
run; the upgrade check reported REQUIRED, with 38 runtime files changed). It went first so that the
registry knew the Cutfile `d6` range before any cut carrying one was published. Health ok; the
verified pre-upgrade snapshot is `~/diamond-registry-backups/cutbackup-2026-11-22-002138-pre-189b9974`.
Then 12 cuts were published (below), and `tools/verify_registry_launch.d6` passed for all 26 public
cuts. `?d6=1.3.1` resolves http to 0.2.7 and `?d6=1.4.0` to 0.2.8.

Previous runtime revision: `5892351a8181daae50cbbc68b5ba677ef2ceff7d` (tag v1.3.1 on `main`, deployed
2026-11-21 UTC (04:05) with `tools/deploy_registry.sh --revision=v1.3.1` after its dry run; the
upgrade check reported REQUIRED because the http code and `tools/facet.c` the registry uses
changed, plus 21 runtime files). Health ok, `DIAMOND_JIT=1` kept, and all 23 public cuts passed
resolve, digest, load and reinstall; the verified pre-upgrade snapshot is
`~/diamond-registry-backups/cutbackup-2026-11-20-195928-pre-5892351a`. The cuts that changed for
1.3 (http 0.2.7, html 0.1.0) were published before the release, so none was published with it.
1.3.0 was never deployed here: the compile fuzzer found a heredoc bug first, fixed in 1.3.1.

Previous runtime revision: `6372c57446c836bf32c5b3eb34ca8de6263c8def` (tag v1.2.0 on `main`, deployed
2026-11-20 UTC (17:19) with `tools/deploy_registry.sh --revision=v1.2.0` after its dry run; the
upgrade check reported REQUIRED because the gremlin, http and mjolnir code the registry loads
changed, plus 32 runtime files). Health ok, `DIAMOND_JIT=1` kept, and all 22 public cuts passed
resolve, digest, load and reinstall; the verified pre-upgrade snapshot is
`~/diamond-registry-backups/cutbackup-2026-11-20-091539-pre-6372c574`. The cuts that changed for
1.2.0 were published before the release (credentials 46 and 47, below), so none was published with it.

Previous runtime revision: `8fc5a2d5c239ebc84ba87b9ea1f6d4b24b4ee758` (tag v1.1.0 on `main`, deployed
2026-11-19 UTC (09:22) with `tools/deploy_registry.sh --revision=v1.1.0` after its dry run; the
upgrade check reported REQUIRED because 14 runtime files the registry loads changed). Health ok,
`DIAMOND_JIT=1` kept, and all 20 public cuts passed resolve, digest, load and reinstall; the
verified pre-upgrade snapshot is `~/diamond-registry-backups/cutbackup-2026-11-19-011942-pre-8fc5a2d5`.
No cut changed in 1.1.0, so none was published.

Previous runtime revision: `91fdb43a2457d5c6d32947d7b271003d45a6a1bb` (tag v1.0.0 on `1.0`, deployed
2026-11-17 UTC with `tools/deploy_registry.sh --force --revision=v1.0.0` after its dry run; the
upgrade check reported OPTIONAL because only `src/main.c`, the version string, changed, and it
was forced so production runs the release). Health ok, `DIAMOND_JIT=1` kept, and all 20 public
cuts passed resolve, digest, load and reinstall; the verified pre-upgrade snapshot is
`~/diamond-registry-backups/cutbackup-2026-11-16-174019-pre-91fdb43a`. No cut changed in 1.0.0,
so none was published.

Previous runtime revision: `3d8eb74cab0f35accf5fbe3ac76475034b1da24e` (main after the rc6 records, deployed
2026-11-15 UTC with `tools/deploy_registry.sh --revision=3d8eb74c...` after its dry run; the
upgrade check reported REQUIRED because the cuts it loads, its pages and facet changed). This is
the 1.0.0-rc6 runtime plus facet's cuts.rolld6.codes default. Health ok, `DIAMOND_JIT=1` kept, and
all 20 public cuts passed resolve, digest, load and reinstall; the verified pre-upgrade snapshot
is `~/diamond-registry-backups/cutbackup-2026-11-15-141503-pre-3d8eb74c`.

Previous runtime revision: `ef4cb8f02e9c0e2dae5d0f16eb4b397eaae024ba` (main after #569, deployed
2026-11-14 UTC; 1.0.0-rc5 plus the negative-literal binding and the IO.poll trapped-signal fix).

Previous runtime revision: `b83d3882027ee511565aa48497940c98493a5786` (main after #550, deployed 2026-11-12 UTC
with `tools/deploy_registry.sh --revision=b83d3882...` after its dry run; the upgrade check
reported REQUIRED because the registry loads logger, bumped to 0.5.3). The runtime is
unchanged from rc4; only the bundled cuts differ. database_config 0.2.3, logger 0.5.3,
network_safety 0.2.3 and rack 0.2.3 were published first with a scoped 30-minute credential
(revoked afterwards). The VM bundle passed the HTTPS publish/install, monitoring,
administration and restore tests; all 20 public cuts passed resolve, digest, load and
unchanged-lock reinstall. `DIAMOND_JIT=1` and the worker settings were preserved.

On 2026-11-12 `catalog.html` and `cut.html` in the live app directory were replaced with
their main `230de947` versions (#553/#554, the brand written as D6). The app reads them on
each request, so no restart was needed. The previous copies are in
`/root/diamond-brand-d6-20261112/registry/`; nothing else in the release changed.

On 2026-11-14 the same two files were replaced with their main `95a7b3fd` versions (#575/#576:
the brand written as lowercase d6 again, and the die logo with white pips turned with the
square). No restart. The previous copies are in `/root/diamond-brand-d6-lowercase-20261114/registry/`.
The /docs pages got only the D6 → d6 text change applied to the live rc5
build (not a rebuild from main, whose docs describe unreleased features); the previous /docs tree
is in `/root/diamond-brand-d6-lowercase-20261114/docs/`. Later that day #577/#578 (main `b672d9e5`) shrank
the logo pips for more padding; the pages were swapped again the same way, with the copies they
replaced in `/root/diamond-brand-d6-lowercase-20261114/registry-before-small-pips/`.

On 2026-11-15 UTC the registry's canonical address became cuts.rolld6.codes: certbot issued
one certificate (`--cert-name cuts.rolld6.codes`, expires 2027-02-13) covering it and the former
address, and `diamond-registry.conf` serves both names from the same server block (the backup
is `/root/registry-domain-backup-20261115T043358Z`). facet does not follow redirects, so the
former address keeps serving instead of redirecting. Health, catalog and a fresh
`facet install` from cuts.rolld6.codes were checked externally on both names.

cookies 0.2.4 (#555/#556: `Secure` session cookie under `DIAMOND_ENV=production`, `Path=/`) was
published on 2026-11-13 UTC with a 30-minute `publish:cookies` credential for the owner subject
`diamond-language` (id 41, revoked afterwards; id 40 was issued for the wrong subject, got a 403
and was revoked unused). The published sha256 `edf23867...` matches the reviewed inventory, and a
fresh `facet install` resolved it. The registry itself does not load cookies, so no redeploy.

On 2026-11-15 UTC, for 1.0.0-rc6, the `##` doc-comment patch releases of all 20 public cuts were
published from `1.0` `0b310af1` after a verified snapshot
(`cutbackup-2026-11-14-212624-pre-rc6-cuts`, since pruned by the next registry deploy), with one 30-minute
credential for `diamond-language` (id 42, a `publish:` scope for each cut, revoked afterwards):
active_record 0.21.3 (`a8685a1f...`), arel 0.35.5 (`3897dc2f...`), cookies 0.2.5 (`c791b4e0...`),
database_config 0.2.4 (`ffad1fc0...`), div 0.3.3 (`d7d4945d...`), graphql 0.3.5 (`085450c4...`),
graphsql 0.2.5 (`205b589a...`), gremlin 0.5.5 (`3395164a...`), http 0.2.5 (`2ac86770...`), jobs 0.2.3
(`721152d4...`), log_viewer 0.2.3 (`bba758a6...`), logger 0.5.4 (`e52c48cb...`), minitest 0.1.4
(`ac9ac514...`), mjolnir 0.4.2 (`6d3d6b58...`), multipart 0.3.3 (`47eb60c5...`), network_safety 0.2.4
(`24d60452...`), rack 0.2.4 (`11851689...`), redis 0.2.4 (`233dfdd0...`), registry 0.3.2 (`0970af32...`),
websocket 0.2.3 (`ebe69e09...`). Every digest matched `docs/registry-launch-inventory.json`, and
`tools/verify_registry_launch.d6` passed for all 20. The registry service was not redeployed (it
still loads its bundled cuts from `ef4cb8f0`). The same day `catalog.html` and `cut.html` were
replaced with their `1.0` `0b310af1` versions (links to rolld6.codes, cuts.rolld6.codes and
diamond-language/d6); no restart, previous copies in `/root/registry-pages-rolld6-20261115/`.

graphql 0.3.6 (#607: `Schema.from_sdl`, `GraphQL::App`, directive middleware, `GraphQL::Fail`) was
published on 2026-11-18 UTC from main `0af816e4` with a 30-minute `publish:graphql` credential for
`diamond-language` (id 43, revoked afterwards). The published sha256 `25f3d48a...` matches
`docs/registry-launch-inventory.json`, and `tools/verify_registry_launch.d6` passed for all 20 public
cuts. The registry does not load graphql, so no redeploy.

http 0.2.6, gremlin 0.5.6, mjolnir 0.4.3 and rack 0.2.5 (#615: no body in HEAD responses, rack
`HeadAsGet`, mjolnir `:bool` read as Bool) were published on 2026-11-19 UTC from main `78d57b7b`
with one 30-minute credential for `diamond-language` scoped to `publish:` each of the four (id 44,
revoked afterwards). The published sha256s match `docs/registry-launch-inventory.json`, and
`tools/verify_registry_launch.d6` passed for all 20 public cuts. The running registry keeps its
bundled http/gremlin/rack until its next deploy.

cookies 0.2.6, gremlin 0.5.7, mjolnir 0.4.4 and websocket 0.2.4 (#616, the chat dogfood gaps:
`Csrf` form field, partial gremlin `limits`, `validate_format` with a Regexp, a WebSocket client)
were published on 2026-11-20 UTC from main `5086f918`, after a verified laptop snapshot
(`~/diamond-registry-backups/pre-chat-gaps-cuts-20261120T043238Z`), with one 30-minute credential
for `diamond-language` scoped to `publish:` each of the four (id 45, revoked afterwards). The
published sha256s match `docs/registry-launch-inventory.json`, and `tools/verify_registry_launch.d6`
passed for all 20 public cuts. The running registry keeps its bundled cookies/gremlin until its
next deploy.

csv 0.1.0 and toml 0.1.0, two new cuts (#617), were published on 2026-11-20 UTC from main
`9a561b36`, after a verified laptop snapshot (`~/diamond-registry-backups/pre-csv-toml-20261120T052428Z`),
with one 30-minute credential for `diamond-language` scoped to `publish:csv,publish:toml` (id 46,
revoked afterwards). The published sha256s match `docs/registry-launch-inventory.json`, and
`tools/verify_registry_launch.d6` passed for all 22 public cuts. The registry loads neither, so no
redeploy.

active_record 0.21.4, arel 0.35.6, jobs 0.2.4 and toml 0.1.1 (#618, gaps from the ledger dogfood
app) were published on 2026-11-20 UTC from main `40262415`, after a verified laptop snapshot
(`~/diamond-registry-backups/pre-ledger-gaps-20261120T063953Z`), with one 30-minute credential for
`diamond-language` scoped to `publish:arel,publish:active_record,publish:jobs,publish:toml` (id 47,
revoked afterwards). The published sha256s match `docs/registry-launch-inventory.json`, and
`tools/verify_registry_launch.d6` passed for all 22 public cuts. The registry uses mjolnir, not
active_record, so no redeploy.

http 0.2.7 (#623, gaps from the linkcheck dogfood app: relative redirect `Location`, a size limit
on close-delimited bodies and `max_body_bytes`, `http_serve` host/ready/stop) was published on
2026-11-20 UTC from main `fd0ddfd9`, after a verified laptop snapshot
(`~/diamond-registry-backups/pre-linkcheck-gaps-20261120T195123Z`), with a 30-minute credential for
`diamond-language` scoped to `publish:http` (id 48, revoked afterwards). The published sha256
`c654347b6c636f2ab3b67a2b7f6d9bbe95fb6df439fc90661b3d27835c3c84e1` matches
`docs/registry-launch-inventory.json`, and `tools/verify_registry_launch.d6` passed for all 22 public
cuts. No redeploy: the registry's own locked dependencies did not change.

html 0.1.0, a new cut (#625: HTML parsing and CSS selectors, the last gap from the linkcheck
dogfood app), was published on 2026-11-21 UTC from main `040b8661`, after a verified laptop
snapshot (`~/diamond-registry-backups/pre-html-cut-20261121T021426Z`), with a 30-minute credential
for `diamond-language` scoped to `publish:html` (id 49, revoked afterwards). The published sha256
`e6c0ff3111aa8d443300676f310fe48431fd5200e15cdfd8a00891da5ac3ef28` matches
`docs/registry-launch-inventory.json`, and `tools/verify_registry_launch.d6` passed for all 23 public
cuts. No redeploy: the registry doesn't use html.

markdown 0.1.0 and mustache 0.1.0, two new cuts (#629, gaps from the folio dogfood app: the
docs-site Markdown renderer as a cut, and Mustache templates rendered at run time), were published
on 2026-11-21 UTC from main `bcdb9783`, after a verified laptop snapshot
(`~/diamond-registry-backups/pre-folio-cuts-20261121T070727Z`), with one 30-minute credential for
`diamond-language` scoped to `publish:markdown,publish:mustache` (id 50, revoked afterwards). The
published sha256s (markdown `f8e0532e8c706dc577c1ce3d3057349c1ee916342c9d736de4f01c05d36f62e0`,
mustache `b7419825a206c439f66126123b0ecde9b9a1fe20563e947676eca0b4732fce05`) match
`docs/registry-launch-inventory.json`, and `tools/verify_registry_launch.d6` passed for all 25
public cuts. No redeploy: the registry uses neither.

cookies 0.2.7, csv 0.1.1, div 0.3.4, gremlin 0.5.8, html 0.1.1, http 0.2.8, redis 0.2.5,
registry 0.3.3, toml 0.1.2 and websocket 0.2.5 (fixed for 1.4.0's character Strings, each with
`"d6": ">=1.4.0"`), graphql 0.3.7 and terminal 0.1.0 (new) were published on 2026-11-22 UTC from
the v1.4.0 tag, right after the registry upgrade above and its snapshot, from a seed trimmed with
`tools/trim_seed_to.d6`. One 30-minute credential for `diamond-language` was scoped to the 12
`publish:` names (id 51, revoked afterwards). Every published sha256 matches
`docs/registry-launch-inventory.json`. `tools/publish_registry_seed.d6` needed a fix first: it
compared archive sizes and sent Content-Length with `length()`, which counts characters from 1.4.0.

cancellation 0.7.2, first published (the threads guide recommends it, and the kiln dogfood app
needed it from the registry), was published on 2026-11-22 UTC from main `7329d94a` with a
30-minute credential for `diamond-language` scoped to `publish:cancellation` (id 52, revoked
afterwards). No snapshot was taken first; a first publication only adds a cut. The published
sha256 `9dc2cd0dcf3796761659482fe9362074619d6708301aa9a7dda849f2a5eba1f4` matches
`docs/registry-launch-inventory.json`, and `tools/verify_registry_launch.d6` passed for all 27
public cuts. No redeploy: the registry doesn't use cancellation.

HTTP 0.2.9 was published on 2026-11-23 UTC from `v1.5.0` (`046e79b4`).
The pre-publication snapshot `~/diamond-registry-backups/pre-d6-1.5.0-http-0.2.9`
passed restore verification. The published archive SHA-256
`555518640d0934762be0933de3e256c8bb3adf5c42bc07afa45f6662e9da9eec`
matches the reviewed inventory. Credential 53 had a 30-minute lifetime and
the `publish:http` scope. It was revoked after publication and its local file
was removed. Public verification resolved, digest-checked, loaded, and
reinstalled all 27 cuts from an unchanged lockfile.

Arel 0.35.7, HTTP 0.2.12, Gremlin 0.5.11 and WebSocket 0.2.6 were published
on 2026-11-26 UTC from main `bc4883b2` in dependency order. All four returned
SHA-256 digests matched the reviewed inventory. The pre-publication snapshot
`~/diamond-registry-backups/pre-d6-1.7-cuts-bc4883b2/snapshot` passed restore
verification. Credential 54 was scoped to the four cuts, issued for 30 minutes
and revoked after publication. Public verification resolved, digest-checked,
loaded and reinstalled all 27 cuts from an unchanged lockfile.

resend 0.1.0, first published (Pheint's `PHEINT_MAILER=resend`, generalized from Goblin's
Resend adapter), was published on 2026-11-28 UTC from `resend-cut` `5c4101f7` with a 30-minute
credential for `diamond-language` scoped to `publish:resend` (id 56, revoked afterwards; its local
file was removed). No snapshot was taken first; a first publication only adds a cut. The published
sha256 `2b59b1ee2a6df6445a447ca21729c8cdb1e774c7e6dbc717d66cc201de2c2ba1` matches
`docs/registry-launch-inventory.json`. No redeploy: the registry doesn't use resend.

Previously `0e482f26c56854c4c41c6c82d093ad04f6569a21` (v1.0.0-rc4, deployed 2026-11-12 UTC (2026-11-11 Pacific)
with `tools/deploy_registry.sh --revision=v1.0.0-rc4 --force` after its dry run).
The fresh snapshot at
`~/diamond-registry-backups/cutbackup-2026-11-11-213807-pre-0e482f26/snapshot`
passed off-host restore verification before activation. The Ubuntu 26.04 VM
bundle passed HTTPS integration/restore and seed checks; production health and
all 20 public cuts passed resolve, digest, load and unchanged-lock reinstall.
The running executable matched the verified bundle. Existing `-O3`/LTO,
`DIAMOND_JIT=1` and worker settings were preserved. No cut changed or was
republished. Pheint, SkindicateV3, marketing/docs/browser runtime and all four
native packages were updated and verified in the same rollout. See the
[rc4 operations record](../../../docs/release-1.0.0-rc4-operations.md).

Previously `fdf6ab487f03fde5ece43290714a8f48b0922a16` (v1.0.0-rc3, deployed 2026-11-11 with
`tools/deploy_registry.sh --revision=v1.0.0-rc3 --force`, after its dry run and a restore-verified
snapshot at `~/diamond-registry-backups/cutbackup-2026-11-11-154444-pre-fdf6ab48/snapshot`).
The Ubuntu 26.04 VM bundle passed the registry HTTPS integration and seed verification;
production health and all 20 public cuts passed resolve, digest, load and unchanged-lock reinstall
checks. The runtime retains `-O3 -march=x86-64-v3` and `DIAMOND_JIT=1`. No cuts changed or were
republished. Pheint and SkindicateV3 also run the same rc3 runtime; the marketing/docs/WASM site
and all four native packages were released together. See the
[rc3 operations record](../../../docs/release-1.0.0-rc3-operations.md).

Previously `0880b6a6831d28b2411f1bb72a6ffe073308f2d8` (v1.0.0-rc2, deployed 2026-11-10 with
`tools/deploy_registry.sh --revision=v1.0.0-rc2 --force` after a verified snapshot, at the owner's
request). The runtime is now built at `-O3 -march=x86-64-v3` and runs with `DIAMOND_JIT=1` (added to
`/etc/diamond-registry.env`); steady RSS right after the restart was 128 MB. No cut was published:
none changed after v0.29.0. The deploy's public verification resolved, digest-checked, loaded and
reinstalled all 20 public cuts.

Previously `e42eba00dd8e3b51d51cf99083697ba3b69062d1` (v0.26.0, deployed 2026-11-05 with
`tools/deploy_registry.sh --force`).

With v0.29.0 (2026-11-08), after a verified snapshot, a 30-minute credential (37, `publish:gremlin`,
revoked) published gremlin 0.5.4 (sha256
`3e88dc67313f0a593e33f6041330ada731dfbea230da6ed9e4a934b6bf731bf8`; a test-only change: its multi-shutdown test
waits for closed duplicates before slow-mode shutdown). The runtime was not upgraded.
`tools/verify_registry_launch.d6` passed for all 20 public cuts.

v0.23.0 (`8a43ef3b0aa13a329180ed154f08641afb51615b`, the first d6 release) was
deployed 2026-11-02 with `tools/deploy_registry.sh` after a verified snapshot). The upgrade comes
first this time because older registries predate `Cutfile`; its own public verification then failed
as expected (the seed pins versions not yet published; `--no-verify` is the flag for this order).
After a second verified snapshot, one 30-minute credential (36, `publish:` for each cut, revoked)
published the `Cutfile` patch of all 20 public cuts: arel 0.35.4, active_record 0.21.2, cookies
0.2.3, database_config 0.2.2, div 0.3.2, graphql 0.3.4, graphsql 0.2.4, http 0.2.4, logger 0.5.2,
gremlin 0.5.3, jobs 0.2.2, log_viewer 0.2.2, minitest 0.1.3, mjolnir 0.4.1, multipart 0.3.2,
network_safety 0.2.2, rack 0.2.2, redis 0.2.3, registry 0.3.1 and websocket 0.2.2 (digests in
`docs/registry-launch-inventory.json`). `tools/verify_registry_launch.d6` then passed for all 20.
facet 0.22.0 and older cannot install these releases.

v0.22.0 (`1ef04ee578dba796f808d69998e22e1e308244dd`) was deployed
2026-11-01 with `tools/deploy_registry.sh` after a verified snapshot. Before the upgrade, after
its own verified snapshot, one 30-minute credential (35, `publish:` for each cut, revoked) published
arel 0.35.3, active_record 0.21.1, graphsql 0.2.3, mjolnir 0.4.0 and registry 0.3.0 (digests in
`docs/registry-launch-inventory.json`). `tools/verify_registry_launch.d6` passed for all 20 public
cuts before and after the upgrade. Startup backfilled `release_details` for all 128 served releases,
and `scrub.d6` found no bad blobs. `REGISTRY_BLOB_REDIRECT` is not set: the service still sends blobs
itself. The upgrade installed the shipped unit (`StateDirectoryMode=0710`), which is harmless while nginx is outside the service group (see OPERATIONS.md).

v0.21.0 (`43b640d06afefc5def1a3c5b2129e778a0296791`) was deployed
2026-10-31 with `tools/deploy_registry.sh` after a verified snapshot. Before that upgrade,
after its own verified snapshot, one 30-minute credential (33, `publish:` for each cut,
revoked) published arel 0.35.2 (sha256
`a4619e3d550e6b8f26196444c43949768ad024854b1381b55e0c964307f9502a`), http 0.2.3
(`0837a33c1b5ab2cd16067e5b95db0911ebf6b52825db9d19df6bae2a4bc8583f`) and mjolnir 0.3.3
(`0fb62ca3f7ca12f492fb3abbffd6ec55f8792d3a0c616d4924b891de6c51f65d`).
`tools/verify_registry_launch.d6` passed for all 19 public cuts before and after the upgrade.
After that upgrade, the same day and after its own verified snapshot, a 30-minute credential (34, `publish:graphql`, revoked)
published graphql 0.3.3, which reports lexer errors as request-level errors (sha256
`c01fa0ab83f6682623617156c5b06fec8ff98f34d9626a81f5a926be431cf762`). Verification passed for all 19 public cuts.
The running registry's bundled seed still pins graphql 0.3.2 until its next deploy.
v0.20.2 (`695525d51174e93d46d9a041c23d91a0fb7650f0`) was deployed 2026-10-26 the same way. Before that upgrade,
after a second verified snapshot, one 30-minute credential (32, `publish:` for each of the
19 seed cuts, revoked) published cookies 0.2.2, graphql 0.3.2, graphsql 0.2.2, http 0.2.2,
redis 0.2.2 and minitest 0.1.2 (digests in `docs/registry-launch-inventory.json`); the other
13 seed cuts were identical retries. `tools/verify_registry_launch.d6` passed for all 19
public cuts before and after the upgrade. v0.20.1 (`2fcde4dc`) was deployed 2026-10-25, with
a patch release of every public cut (credential 31) and mjolnir 0.3.2 (sha256
`1d428669bd57db668f44f97b4e8d4a2476bf662d6823bc9c7253343db2eaad51`).
v0.20.0
(`1fd92adc`) was deployed earlier the same day with 19 cuts. v0.19.1 (`3b565861`) was deployed 2026-10-24 the
same way with 18 cuts. v0.19.0 (`961519af`) was deployed 2026-10-23 after verified snapshots
and Ubuntu HTTP/nginx/systemd staging checks.
The installed unit now starts `app.d6`; the upgrade preserves and restores the
previous unit as well as the release symlink on failure. All 19 new public cut
identities and all 18 retained legacy seed identities passed resolution, digest,
load, and locked-reinstall verification. See the 0.19 publication record below.

Previously `80810745f97a1ff27c1943515b6851117700afd1` (main, deployed
2026-10-19 with `tools/deploy_registry.sh` after a verified backup; the eleven cuts published on 2026-10-18
and graphsql 0.1.4 were already live, and `tools/verify_registry_launch.di` passed for all 18 cuts);
previously `bb35699e95bd3b9c8521d61e0d85e32417c59009` (v0.18.0, deployed
2026-10-18 with `tools/deploy_registry.sh` after a verified backup; the gremlin 0.4.4, graphql 0.1.6 and
mjolnir 0.2.3 cuts had been published earlier, and `tools/verify_registry_launch.di` passed for all 18 cuts);
previously `c9622650766b2f732693003efa7b2c2ce8ee6b3d` (v0.16.0, deployed
2026-10-16 the same way, no cut published);
previously `7f76de9d6e9c8397a0796e377e2da3610a2fc17d` (v0.14.0, deployed 2026-10-14 the same way);
previously `54c37ee66475dfbefde4e3620891f69d7532fdef` (main, deployed
2026-10-12 with `tools/deploy_registry.sh` after a verified backup; the bundled seed pins
`arel` 0.34.5, which was published the same day with a 30-minute credential (revoked,
archive sha256 `323edea3234d63777acf49fd57eb93ffe159688cb051e64e3596c2b228c92acf`), after
which `tools/verify_registry_launch.di` passed for all 18 cuts);
previously `8d64ab965949defcec3c9a0e066a79b2849d90b5` (main, deployed
2026-10-08 with `tools/deploy_registry.sh --no-verify` after a verified backup; it
carries the cut-card README previews and `arel` 0.34.4 in the bundled seed; `arel` 0.34.4
and `mjolnir` 0.1.0 were published the same day with a 30-minute credential (revoked); `mjolnir` 0.2.0 followed the same day the same way (archive sha256 `26614367548c192da3ca5c133aa5f58c914cc374b48ce3ddd7ab01e404caf58b`);
previously `6dfb7dae` (the `versions` merge
sort and the 18 README patch releases, published the same day), `8441e05c` from 2026-10-06, `c7eb036b`, `be0eb0ca` for 0.10.2,
`d951b2ac` for 0.10.1, `a4eabf76` for 0.9.2 and `26758cbfdd516860c21944d4bbfbcb2321947f18`
from 2026-09-25 for cut show pages;
earlier `822114807fbc9cbdd579f29fec4e0958da8b78df` from
2026-09-24, launch revision `f90c10bd`), built in the local Ubuntu 26.04 QEMU guest with x86-64-v3 release
flags. Only the current expanded release is kept under `releases/`; verified rollback archives are retained with the backups. Schema
migration `2026092401` (nullable `releases.maintainers`) is additive. A verified
snapshot was taken immediately before the upgrade. Registry files live under
`/opt/diamond-registry/releases/<revision>` with a `current` symlink; application
state is `/var/lib/diamond-registry`. This separate root avoids the existing
Skindicate application's restricted `/opt/diamond` directory.

The registry and nginx services are active and enabled. The registry runs
as `diamond-registry` with `ProtectSystem=strict` and `NoNewPrivileges=yes`.
The droplet's other sites (the Skindicate app on skindicate.art and
modartist.app) were checked after activation.

**Always address the host as `root@rolld6.codes`** in d6 tooling, scripts,
and docs. The droplet currently also hosts Skindicate, which is expected to move
to its own server; d6 deployments must keep working when it does and must
never target a Skindicate hostname.

**Reboot drill, 2026-09-24:** after a verified snapshot, the host was rebooted at
05:40:15Z and booted at 05:40:24Z. Caddy (since retired), nginx, `diamond-registry`, and
`skindicate` started unattended with no failed units; the registry passed its
loopback health check; all four sites returned their usual statuses externally;
and `verify_registry_launch.di` reinstalled all 18 cuts. Outage was about 30 s.

**Certificate renewal:** certbot's `certbot.timer` renews each certificate about
30 days before expiry through the `/var/www/letsencrypt` webroot, and
`/etc/letsencrypt/renewal-hooks/deploy/reload-nginx` reloads nginx afterwards.
The certificates issued 2026-09-25 expire 2026-12-24, so the first real renewals
are due around 2026-11-24. `certbot renew --dry-run --no-random-sleep-on-renew`
succeeded for all four names on 2026-09-25.

**Renewal readiness check, 2026-11-07:** the host now holds six certbot
certificates: the four above, `pheint.skindicate.art` (expires 2027-01-29) and
the former site domain (expires 2027-01-20). An external `openssl s_client` showed each
name serving its certbot certificate (Let's Encrypt), `certbot.timer` was enabled and
active (twice daily), its last run exited cleanly, the deploy hook was in place,
`nginx -t` passed, and `certbot renew --dry-run --no-random-sleep-on-renew` succeeded
for all six. The first real renewals are still ahead (about 2026-11-24 for the four
names expiring 2026-12-24); after that, confirm the new expiry
(`certbot certificates`, or `openssl s_client` from outside) and record it here.

The initial seed contained 24 cuts. At the operator's request, `dials`,
`active_auth`, `active_discussion`, `active_karma`, `active_social`, and
`active_tagging` were subsequently unpublished through audited takedowns.
The public launch inventory now contains **18 cuts**. On 2026-09-24 each gained a
patch release declaring `maintainers` (the current seed inventory), published with
a one-hour name-scoped credential that was then revoked. The 18 launch versions,
which predate `maintainers`, were then taken down ("Superseded by maintained
release") with a ten-minute admin credential, also revoked; each cut now serves
only its maintained x.y.1 release, and the catalog shows one row per cut.
facet 0.7.0 rejects archives that declare `maintainers`, so it cannot install
the current releases; use a newer facet. `verify_registry_launch.di` passed. No retained cut depends
on the removed cuts. Takedowns hide metadata and archive downloads while retaining
internal audit records and immutable version tombstones; those exact versions
cannot be republished. The source packages remain in the repository.
The publication and takedown credentials were temporary and have been revoked.
Initial published ownership belongs to `diamond-language`.

External HTTPS verification confirmed exactly 18 catalog releases, 404 responses
for each removed release's metadata and archive, and successful facet resolution,
digest checks, loading, and locked reinstall of every retained cut. The revised
seed also passed local reproducibility and dependency-closure checks.

## 0.19.0 publication, 2026-10-23

The [v0.19.0 release](https://github.com/diamond-language/d6/releases/tag/v0.19.0)
tags `961519af64c36a27a3efccbea5d71248e7678e28`, tested by all 29 checks in
PR #301. It updates the 19 already-public cut names, without adding another
public name. The exact versions, dependency ranges, sizes, and SHA-256 digests
are frozen in [registry-0.19-inventory.json](../../../docs/registry-0.19-inventory.json).
That inventory is the 18-cut seed plus Mjolnir 0.3.1. Cancellation remains
source-only; the six withdrawn cuts remain unavailable.

Each missing version was checked before publication. Credential **29** had
only the 19 name-specific `publish:` scopes and a 30-minute lifetime. It stayed
on the registry host, was revoked after publication, and its secret file and
temporary publication payload were removed. Database revocation was verified.
The public catalog contains exactly the reviewed 19 latest identities. The new
cohort and the old 18-cut seed both resolved, matched their reviewed hashes,
loaded, and reinstalled from unchanged locks. Fresh Mjolnir 0.3.1/Arel 0.35.0
and legacy Mjolnir 0.2.4/Arel 0.34.6 installs passed the website's changeset,
query, association, and transaction example.

Pre-change database/blob snapshots were restore-verified on the host before
the registry upgrade; the Skindicate database snapshot passed SQLite integrity
and nonempty-data checks. Runtime binaries, static assets, nginx configuration,
and service units were retained in `/root/release-019-backup-20261023`.
After explicit operator approval, these snapshots and rollback files were
copied outside the Git worktrees into a private mode-0700 `.release-019/`
directory. The pre-change and post-release registry snapshots were restored
and verified locally; the downloaded Skindicate snapshot passed gzip and
SQLite integrity checks. The previous Skindicate binary was also retained
locally and matched the original running executable's SHA-256.

The registry deployment dry run completed before the upgrade. The Ubuntu
staging guest passed HTTP publication/install, nginx HTTPS/rate-limit/recovery,
and systemd identity/sandbox/restore checks. Production health, the `.d6`
service command, runtime version, and running executable identity were checked
afterward. The local build VM was shut down after release verification.

## Publishing a new cut version

Seed-time inventory lives in `docs/registry-launch-inventory.json`; a cut that
changes after launch is published on its own. Take and verify a laptop snapshot
first (`tools/fetch_registry_backup.sh`, below). Then:

1. On the host, issue a short-lived credential. **The subject must be a current
   owner of the cut** (`diamond-language` for every launch cut); a credential
   with any other subject gets HTTP 403 even with the right `publish:<name>`
   scope.

   ```sh
   # The service's own sandbox (UMask=0077) runs bin/credentials; the umask here keeps the local file private.
   (umask 077 && tools/deploy_registry.sh run REGISTRY_OPERATOR=<you> bin/credentials issue \
       diamond-language 1800 "publish:<name>" "<reason>" > credential.json)
   ```

2. Prepare the seed (`build/d6 tools/prepare_registry_seed.d6 DIR --expect
   docs/registry-launch-inventory.json`) and trim it to the cuts being published with
   `build/d6 tools/trim_seed_to.d6 DIR NEW_SEED CUT...`, which checks each archive against its
   inventory entry; `tools/publish_registry_seed.d6` publishes every cut in the seed it
   is given. Never publish the whole seed again: versions are immutable.
3. Verify with `tools/verify_registry_launch.d6 https://cuts.rolld6.codes`, delete
   `credential.json`, and revoke the credential
   (`tools/deploy_registry.sh run REGISTRY_OPERATOR=<you> bin/credentials revoke <id> "<reason>"`)
   or let it expire.

gremlin 0.4.0 was published this way on 2026-10-02 and 0.4.2 (a raising handler answers 500)
on 2026-10-17 with a 30-minute credential (revoked; archive sha256
`8cebe7161bc9040642859bd8eebd3d761ca4729918f109b90ca0c123c2dbe782`), after which
`tools/verify_registry_launch.di` passed for all 18 cuts. `div` 0.2.4 (`Div.check_fresh`) followed the same day the same way (archive sha256
`474ba288bae1b16cf8a8799b8b3fe60e9a97087c8a578ad279d19437e0be3872`, credential revoked, verification passed). `gremlin` 0.4.3 (`request["peer_address"]`, sha256
`47b899ebc0e5ea0ca1797fd1874883831207f11e06f1f5e27fe0ae707aea70a1`) and `graphql` 0.1.5 (`Schema#to_sdl`, sha256
`522ecb0e961c9522b4689324536b60746277d1e9ab40a60d754e9313030d90f3`) were published later the same day the same way,
each with its own revoked credential and a passing verification. `mjolnir` 0.2.1 (composite `unique_constraint`, sha256
`bd98ce4a26d8f3405fedd181eaa13166da836f0aaad425b3a0ddc0ad336e18a3`) followed the same way (its seed was prepared with `--selection` naming `arel` and `mjolnir`, then trimmed to mjolnir). `gremlin` 0.4.4 (the shutdown-race fix, sha256
`3193e94ba166304acca80014e79bacc6dc1a2723314df3c507534f25b5d3005b`) followed the same way, with a passing verification of all 18 launch cuts. `graphql` 0.1.6 (`GraphQL::ExecutionError` extensions, sha256
`d4bd03cd6210591b0e42d2b5c36da3fb6eb81b56e8329aab4cb51002bb1c7ed8`) followed the same way (credential 21, revoked), with a passing verification of all 18 launch cuts. `mjolnir` 0.2.2 (composite primary keys, sha256
`abd5244bd466bbe0e0886384c7b3e37a1a8fd95b0950f40596b0bc7206860618`, credential 22) and 0.2.3 (Hash-row updates and `BEGIN IMMEDIATE` transactions, sha256
`3f845a09c545c320840703faa38c3e7b19863a57d6b00d2b2a950c5c6af21987`, credential 23) followed the same way, each credential revoked and each followed by a passing verification. `graphql` 0.1.7 (parser nesting cap, fragments on introspection types, fragment-cycle validation, sha256
`e8109c37cbbec5ecf5eb31ec2358b47bbfea60a8266bf6ab501bbc09bd770933`, credential 24) and `gremlin` 0.4.5 (a handler's stack overflow answers 500, sha256
`536c6072f05b1e41aefc95dc6f921d391f55abd5ca7e546d675f6d549e2ee3bf`, credential 25) followed the same way on 2026-10-18, both credentials revoked, with a passing verification of all 18 launch cuts.
`gremlin` 0.4.6 (the `host` argument that binds a listener to one address, sha256
`5e40bd79a0ecd124f7022a686bc2c6bfc6c711d9398562256dbfa889c71092fc`, credential 26) followed the same way on 2026-10-18, revoked, with a passing verification of all 18 launch cuts.

On 2026-10-19 eleven cuts were published together after a verified laptop snapshot, with one 30-minute credential (credential 27, `publish:<name>` for each of the eleven, revoked afterwards): `arel` 0.34.6 (sha256 `b485d8a5001baac2b790b2a43912cb0bba74b3bfce091d7cc23013291d4af43f`), `active_record` 0.19.5 (sha256 `7db236e823af5a6d73def227a5ba908fe8a985cd0f184b55bcbd9dfacff41946`), `graphql` 0.2.1 (sha256 `d6f62865ff51bcdcfef18d70f5cdb3c2559c49e2bcc2c96648eb403f22c26bf8`), `http` 0.1.3 (sha256 `453d37182c35d0deb17166a7b59c39c8716db7dc054c6fe740c995f2d119fc7e`), `gremlin` 0.4.7 (sha256 `95e2548f5b7f391209fd471dee68c4bba00944aa83fe8d21db31f28c6ee12fd9`), `jobs` 0.1.3 (sha256 `7d0a284a03c4b4d7486f4f866c3befe614c14fabbe3126293a61c2e361146d4f`), `network_safety` 0.1.3 (sha256 `9fb21cae5568472003d2036364dfa988b2c9ce4b436f463d1e9064f75161d923`), `rack` 0.1.3 (sha256 `f2bd03fb212241406c3676d1bb97bb9790a851f473d145c0760b88a38b92ad34`), `redis` 0.1.3 (sha256 `cb0c9486f265926e20d258fdb09710fc576ebc722fa2ad00a841ddc66958490e`), `websocket` 0.1.4 (sha256 `7186d31b7918382b36aba04a5ed711cc66505c962987a9381c65725aeaaffaa7`), `mjolnir` 0.2.4 (sha256 `8df73f569a146e0d1c122f9f012705dbdac1e0c4a10c3d25fa71fe521144a831`). They carry the review fixes: the `graphql` strictness and query limits, the `gremlin` per-request connection, the `rack`, `http`, `websocket`, `redis`, `jobs` and `network_safety` hardening, the `arel` bind-order fix, and the `mjolnir` MySQL/MariaDB writes. `graphql` 0.2.x is a breaking line for `graphsql` 0.1.3, whose range stops at `graphql` 0.1.x, so `tools/verify_registry_launch.di` failed on the mismatch until `graphsql` 0.1.4 (which depends on `graphql ^0.2.0`) followed.
`graphsql` 0.1.4 (sha256 `7a1d5253251075d2b70deb048b2bb6c09e2b8f468000037e01c0abe01b9a172d`, credential 28, `publish:graphsql`, revoked) followed the same day, after which `tools/verify_registry_launch.di` passed for all 18 launch cuts. The registry service was not redeployed for these publications and at that point still served from release `bb35699e`.

`minitest` 0.1.0, a new cut (the minitest library as a development dependency), was published on 2026-10-25 the same way after a verified laptop snapshot (sha256
`6e7976ef0ce8e13403861b7219ad871211dee0bec7f65ac40d84b5b1063a89f5`, credential 30, `publish:minitest`, revoked), after which `tools/verify_registry_launch.d6` passed for all 19 launch cuts.

## Host disk and logs

The droplet has 25 GB. As of 2026-09-24 the journal is capped at 100M (10M files,
14 days) via `/etc/systemd/journald.conf.d/size.conf`; rsyslog and nginx logs
rotate daily or at 10M, keeping 2 and 3 copies, with logrotate running hourly
(`logrotate.timer.d/hourly.conf`). Do not keep old application binaries or
releases on the host. Skindicate's uploads (~8.3G) are the largest real data.

## Proxy and certificates

nginx owns ports 80 and 443 for every site on the host: skindicate.art,
modartist.app (a redirect), rolld6.codes (static files; the former site domains
redirect to it), and cuts.rolld6.codes.
Files in `/etc/nginx/conf.d/`:

- `00-common.conf` (from `nginx-host.conf.example`): TLS settings, the port-80
  server that answers ACME HTTP-01 challenges from `/var/www/letsencrypt` and
  redirects everything else to HTTPS, and a TLS default that refuses unknown names.
- `rolld6.conf` (from the marketing repository's `deploy/nginx.conf`): the static site on
  rolld6.codes, served from `/var/www/rolld6.codes`, and the former site domains' redirects.
- `diamond-registry.conf` (from `nginx.conf.example`): cuts.rolld6.codes with the
  upload/read/write rate limits and request buffering.
- `skindicate.conf`: Skindicate's own sites, kept in that application's repository.

Each hostname has its own certbot certificate (`certbot certificates`). To add a
hostname, point DNS at the host, run `certbot certonly --webroot -w
/var/www/letsencrypt -d <name> --cert-name <name>`, then add its server block.
Validate with `nginx -t` before `systemctl reload nginx`. Client identity for
rate limits is the TCP peer; no forwarded headers are trusted. The registry stays
on port 18120 and Skindicate on 18110; the host firewall allows only SSH, 80, and
443. Caddy is installed but stopped and disabled; its last configuration and the
pre-migration nginx/Caddy configs are in `/root/proxy-migration-20260925T050335Z`.

## Monitoring

Goblin, Pheint, Skindicate 4, Summit and WhatUp send metrics and request traces to New Relic with the `opentelemetry` cut. The
license key and the other `OTEL_*` settings are in each one's `/etc/NAME/NAME.env` (root, 0600). Since `deploy` 0.6.0
each deploy is a trace there too, and every service reports its full commit and d6 version; the dashboard shows both on its Deploys page. Skindicate 4 reports as `skindicate`.

nginx traces the requests it passes to the apps with its own [OpenTelemetry module](https://nginx.org/en/docs/ngx_otel_module.html),
so one trace shows both parts. Ubuntu doesn't package the module. `nginx-otel/build.sh` builds it from nginx's 0.1.2 source
for Ubuntu 26.04's nginx 1.28.3, with a patch: the module always sends each visitor's address, browser and full URL, and its
settings can't turn that off. The apps also report `http.server.queue.duration`, the wait between nginx and a free worker, from
the `X-Request-Start` header the deploy cut's nginx sites send.

| File on the host | What it is |
|---|---|
| `/usr/lib/nginx/modules/ngx_otel_module.so` | the module |
| `/etc/nginx/modules-enabled/50-otel.conf` | `load_module modules/ngx_otel_module.so;` |
| `/etc/nginx/conf.d/01-otel.conf` | the settings, from `nginx-otel/01-otel.conf.example` with the license key; root, 0600 |

To switch nginx's part off, delete the two `.conf` files, run `nginx -t` and reload. Ubuntu's security updates keep nginx at
1.28.3, so they need nothing. **Before upgrading the host to another Ubuntu release, switch it off**: nginx refuses to start with
a module made for a different version. Then build the module for the new version (its number is in `build.sh`).


`newrelic_dashboard.sh` makes or updates the New Relic dashboard, its alerts and the alert email. Run it in your own terminal;
it asks for a New Relic user key, which it doesn't store.

## Remaining inputs and checks

- Launch publisher policy is confirmed: operator-approved maintainers with
  scoped credentials; no self-service registration. Issue only needed name scopes
  with an expiry and retain the credential lifecycle audit trail.
- The current backup choice is manual downloads to the laptop; use the procedure
  below and verify a downloaded snapshot. Retention and recovery targets remain
  operator decisions; automatic off-host backups are not configured.
- Automatic alerts are deferred by the operator as of 2026-09-23. Continue
  manual probes; selecting a receiver and verifying delivery is follow-up work,
  not a blocker for this release.
- Reboot drill passed 2026-09-24 (above). certbot renewal is scheduled and
  dry-run tested but not yet observed: check the expiries after 2026-11-24.
- Finalize 0.7 versus 0.8, release notes, tag, and announcement after verification.

The catalog reads live published rows; the checked-in inventory records the
reviewed public selection.

## Current backup and alert choices

The user prefers **manual downloads to their laptop for now**. The first snapshot
was downloaded to the operator-selected `~/diamond-registry-backups/<dated-directory>/snapshot`
and verified by a temporary local restore on 2026-09-23T18:42:37+00:00.
Database integrity, foreign keys, archive sizes and digests passed. The snapshot
contains 18 public releases and six retained takedowns (24 archive blobs total);
its parent directory is private (0700). Future downloads require a new directory.
Automatic alerts are explicitly deferred; no receiver or automatic off-host
backup schedule is configured. Do not represent
scheduled backups or automatic alert delivery as operational. Recovery can lose
all changes since the last manual snapshot; record when each verified copy was
made and repeat before upgrades, credential changes, and package publication.

Keep backups **outside every source checkout** (the convention is
`~/diamond-registry-backups/`, mode 0700, one dated directory per snapshot) so
they can never be committed or shipped by accident, and keep only the latest
verified snapshot once a newer one has passed restore verification.

On the laptop, select a new private destination yourself and use:

```sh
tools/fetch_registry_backup.sh /your/chosen/new-backup-directory \
  --host root@rolld6.codes \
  --app /opt/diamond-registry/current/app \
  --data /var/lib/diamond-registry
```

Replace the application directory with the installed path containing `backup.d6`.
The helper uses existing SSH keys and strict host-key verification. It snapshots
the running registry into a temporary directory on the server, streams the copy
over SSH, checks that it holds only plain files below `snapshot/` (no links, no absolute or
`..` names), extracts it, and performs a local restore verification with `backup.d6`. It reports success only after database/blob checks pass.
The server temporary copy and local verification copy are removed; the retained
snapshot includes credential digests and must stay private. The destination must
not exist, and a failed transfer removes only the newly created destination.
No transfer is made until an operator supplies the destination and remote paths.

To rehearse recovery without touching a running service:

```sh
diamond applications/registry/backup.d6 restore \
  /your/chosen/backup-directory/snapshot /your/chosen/new-recovery-directory
```

Then run the recovered registry in QEMU, inspect release and credential state,
and perform a facet installation. Follow the service restore procedure when
switching real traffic. Manually run `monitor.d6 https://cuts.rolld6.codes` until
external alert delivery is selected; a successful manual probe does not establish
continuous monitoring.

## Deployment tools

Production is deployed with the deploy cut: `tools/deploy_registry.sh build` and `ship`, as
`OPERATIONS.md` ("When to upgrade, and how") describes. The bundle tools below remain for
installing the registry on another host.

`tools/build_registry_vm.sh <new-output-directory>` builds the committed revision
in QEMU, runs the release-binary HTTPS integration suite, verifies the selected
seed, and produces `registry-deployment.tar.gz`, `SHA256SUMS`, and `REVISION`.
The QEMU guest must match Ubuntu 26.04 x86_64; the target CPU must support x86-64-v3.

`applications/registry/deploy/install_initial.sh <bundle.tar.gz> <sha256>` is a
root-only initial-install helper for the nginx host. It verifies bundle
checksums, installs the dedicated service and the registry's nginx server block,
and removes that block again if `nginx -t` or the reload fails. It refuses existing registry
state. Upgrade an installed registry with
`applications/registry/deploy/upgrade.sh <bundle.tar.gz> <sha256>` after a verified
backup: it stages the release, swaps `current`, restarts, restores the previous
release if the health check fails, and otherwise deletes older releases.
It does not publish packages or configure backup destinations and alert delivery.

For an explicitly approved new seed, use `tools/publish_registry_seed.d6` with the
HTTPS registry URL, `--seed <verified-seed-directory>`, and
`--credentials <private-credential-json>`. Issue short-lived name-scoped credentials
with `credentials.d6`; revoke them after the operation and remove the private file.
The publisher verifies archive identities and respects the live write rate limit.
Do not reuse the original deployed 24-cut seed: use the current 18-cut selection.

Run `build/d6 tools/verify_registry_launch.d6 https://cuts.rolld6.codes` to resolve
all selected cuts into a temporary clean consumer, compare the lock against the
reviewed inventory, load every cut, and reinstall from the unchanged lockfile.

heimdall 0.1.0, a new cut (#689: accounts for GraphQL apps on mjolnir, taken from Pheint and
Goblin), was published on 2026-11-28 UTC from main `6705839a`, with one 30-minute credential for
`diamond-language` scoped to `publish:heimdall` (id 55, revoked afterwards). No registry
snapshot was taken first; the publication only added rows. The published sha256
`06c67d4c15d4485a0910b0a5e7e22c00b3c51a941d5658a2e373eab8d06fd03d` matches
`docs/registry-launch-inventory.json`, and `tools/verify_registry_launch.d6` passed for all 28
public cuts.

gremlin 0.5.12 (#694: request bodies read in linear time) was published on 2026-11-28 UTC from
main `72962053`, with one 30-minute credential for `diamond-language` scoped to
`publish:gremlin` (id 57, revoked afterwards). No registry snapshot was taken first; the
publication only added rows. The published sha256
`f807ddbad603069975c53420f173d25963aafcb746e47f4e1513fae9eb3e943e` matches
`docs/registry-launch-inventory.json`, and `tools/verify_registry_launch.d6` passed for all 29
public cuts (resend 0.1.0 joined the launch selection in the same PR).

logger 0.6.0 and gremlin 0.5.13 (#695: text log lines carry their fields, an `"auto"` format,
`RequestLogging.annotate`; gremlin logs with `"auto"`) were published on 2026-11-29 UTC from main
`27d5d78d`, logger first, each with its own 30-minute credential for `diamond-language` scoped to
`publish:logger` (id 58) and `publish:gremlin` (id 59), both revoked afterwards. No registry
snapshot was taken first; the publication only added rows. The published sha256s
(`20d49157a5ad089cd2e3813f81c32fbcfe1597bebb77565f9b85747b63dada29` for logger,
`d4c216662fbd7ad368feec74d8bef541f22c4f15998c66ffa515af701aee52cd` for gremlin) match
`docs/registry-launch-inventory.json`, and `tools/verify_registry_launch.d6` passed for all 29
public cuts.

Nine README-only patch releases (#698: consistent install steps, clearer long pages, and
html's example fixed to use `require_cut`) were published on 2026-11-29 UTC from main
`0c469ee2`: cancellation 0.7.3, gremlin 0.5.14, heimdall 0.1.1, html 0.1.2, markdown 0.1.1,
mustache 0.1.1, registry 0.3.4, resend 0.1.1 and terminal 0.1.1. One 30-minute credential for
`diamond-language` carried the nine `publish:<name>` scopes (id 60, revoked afterwards). A
verified snapshot was taken first
(`~/diamond-registry-backups/cutbackup-2026-11-29-190228-pre-readme-cuts`). Every published
sha256 matches `docs/registry-launch-inventory.json`, and `tools/verify_registry_launch.d6`
passed for all 29 public cuts.

28 README-only patch releases (#702: current usage instructions; install steps no longer open
with `facet init myapp`, run commands say `d6`, and the log_viewer and div launchers default to
`d6`) were published on 2026-11-30 UTC from main `55c506a3`: active_record 0.21.5, arel 0.35.8,
cancellation 0.7.4, cookies 0.2.8, csv 0.1.2, database_config 0.2.5, div 0.3.5, graphql 0.3.8,
graphsql 0.2.6, gremlin 0.5.15, heimdall 0.1.2, html 0.1.3, http 0.2.13, jobs 0.2.5,
log_viewer 0.2.4, logger 0.6.1, markdown 0.1.2, mjolnir 0.4.5, multipart 0.3.4, mustache 0.1.2,
network_safety 0.2.5, rack 0.2.6, redis 0.2.6, registry 0.3.5, resend 0.1.2, terminal 0.1.2,
toml 0.1.3 and websocket 0.2.7. One 30-minute credential for `diamond-language` carried the 28
`publish:<name>` scopes (id 61, revoked afterwards). A verified snapshot was taken first
(`~/diamond-registry-backups/cutbackup-2026-11-30-040551-pre-usage-cuts`). Every published
sha256 matches `docs/registry-launch-inventory.json`, and `tools/verify_registry_launch.d6`
passed for all 29 public cuts.

29 patch releases with the rewritten API reference (#705: worked examples in every cut's doc
comments, plus fixes in rack, div, heimdall, mjolnir and arel) were published on 2026-11-30 UTC
from main `41a09929`: active_record 0.21.6, arel 0.35.9, cancellation 0.7.5, cookies 0.2.9,
csv 0.1.3, database_config 0.2.6, div 0.3.6, graphql 0.3.9, graphsql 0.2.7, gremlin 0.5.16,
heimdall 0.1.3, html 0.1.4, http 0.2.14, jobs 0.2.6, log_viewer 0.2.5, logger 0.6.2,
markdown 0.1.3, minitest 0.1.5, mjolnir 0.4.6, multipart 0.3.5, mustache 0.1.3,
network_safety 0.2.6, rack 0.2.7, redis 0.2.7, registry 0.3.6, resend 0.1.3, terminal 0.1.3,
toml 0.1.4 and websocket 0.2.8. The first credential (id 62) published four cuts before the
write limit (6 requests a minute, burst 3) answered 429; it was revoked, and a second
20-minute credential (id 63, revoked afterwards) published the rest 12 seconds apart. Space
publications at least 10 seconds apart. No snapshot was taken beforehand; a verified one was
taken afterwards (`~/diamond-registry-backups/cutbackup-2026-11-30-163105-post-api-docs-cuts`).
Every published sha256 matches `docs/registry-launch-inventory.json`, and
`tools/verify_registry_launch.d6` passed for all 29 public cuts.

Four patch releases with examples that now run as written (#707: the doc checker checks
every `# =>` claim and ```output block) were published on 2026-12-01 UTC from main
`33a6c97a`: arel 0.35.10, cookies 0.2.10, graphql 0.3.10 and network_safety 0.2.7. One
15-minute credential for `diamond-language` carried the four `publish:<name>` scopes (id 64,
revoked afterwards); publications were 12 seconds apart. A verified snapshot was taken first
(`~/diamond-registry-backups/cutbackup-2026-12-01-124737-pre-707-cuts`). Every published
sha256 matches `docs/registry-launch-inventory.json`, and `tools/verify_registry_launch.d6`
passed for all 29 public cuts.

Seven releases from #721 (shared app pieces extracted from Goblin, Pheint and Summit) were
published on 2026-12-02 UTC from main `35c91bf6`: mjolnir 0.5.0 (`Migrations.run`,
`open_sqlite`), graphql 0.4.0 (`Endpoint`, `QueryCost`, `max_query_levels`), heimdall 0.1.4,
graphsql 0.2.8 and registry 0.3.7 (widened version ranges), and two new cuts, live 0.1.0 and
blobs 0.1.0. One 30-minute credential for `diamond-language` carried the seven
`publish:<name>` scopes (id 65, revoked afterwards). Publishing without a pause hit the write
limit (429) after five cuts; live and blobs were published a minute later. No snapshot was
taken beforehand. Every published sha256 matches `docs/registry-launch-inventory.json`, and
`tools/verify_registry_launch.d6` passed for all 31 public cuts.

The new deploy 0.1.0 (#726) was published on 2026-12-04 UTC with the 1.9.0 release, from main
`2a0cc678` (sha256 `fe8b23743f85f24371b6042b9a36fefc4619454bb10fa11a270b0a84b9f3bc04`). A
verified snapshot was taken first
(`~/diamond-registry-backups/cutbackup-2026-12-04-081656-pre-deploy-0.1.0`). The seed matched
`docs/registry-launch-inventory.json` exactly and was trimmed to deploy. The first attempt,
with credential 66, failed opening the TLS connection before sending anything; the credential
was revoked and the retry used credential 67 (30 minutes, `publish:deploy`, revoked
afterwards). Both local credential files were shredded. `tools/verify_registry_launch.d6`
passed for all 32 public cuts.

arel 0.35.11 (#732, fixes #731: the prepared-statement cache is bounded to 16 connections per
thread) was published on 2026-12-04 UTC from main `f350aab0` (sha256
`49e053ae935f39c4f6f0cae17a41c9011628c7a9af370085a549c390992be6f6`). A verified snapshot was
taken first (`~/diamond-registry-backups/cutbackup-2026-12-04-092032-pre-arel-0.35.11`). The
seed matched `docs/registry-launch-inventory.json` and was trimmed to arel. Credential 68
(30 minutes, `publish:arel`) was revoked afterwards and its local file shredded.
`tools/verify_registry_launch.d6` passed for all 32 public cuts.

Seven patch releases were published on 2026-12-05 UTC with the 1.9.1 release, from tag `v1.9.1`
(main `76c1596e`): blobs 0.1.1, cookies 0.2.11, graphql 0.4.1, live 0.1.1, logger 0.6.3,
toml 0.1.5 and websocket 0.2.9 (the spellings that last into 2.0; #737, #738, #739). A verified
snapshot was taken first
(`~/diamond-registry-backups/cutbackup-2026-12-05-040828-pre-1.9.1-cuts`). The seed matched
`docs/registry-launch-inventory.json` and was trimmed to the seven cuts. Credential 69
(30 minutes, the seven `publish:<name>` scopes) was revoked afterwards and its local file
shredded. `tools/verify_registry_launch.d6` passed for all 32 public cuts.

The 2.0.0 release (tag `v2.0.0`, main `0e764c6b`, 2026-12-05 UTC) changed no cut, so nothing
was published. `tools/verify_registry_launch.d6` passed for all 32 public cuts afterwards.

`deploy` 0.1.1 (prune only the cut's own backups, #743) was published on 2026-12-05 UTC from main
`193df014` after a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-05-071213-pre-deploy-0.1.1`). The seed matched
`docs/registry-launch-inventory.json` and was trimmed to deploy (sha256 `095a56aa…c1fa`).
Credential 70 (30 minutes, `publish:deploy`) was revoked afterwards and its local file shredded.
`tools/verify_registry_launch.d6` passed for all 32 public cuts.

`deploy` 0.2.0 (directory backups, `spa_paths`, build-step source variables, unit hardening,
#744) was published on 2026-12-05 UTC from main `a245c92c` after a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-05-074553-pre-deploy-0.2.0`). The seed matched
`docs/registry-launch-inventory.json` and was trimmed to deploy (sha256 `723e2594…f451`).
Credential 71 (30 minutes, `publish:deploy`) was revoked afterwards and its local file shredded.
`tools/verify_registry_launch.d6` passed for all 32 public cuts.

`deploy` 0.3.0 (`aliases`, `deploy run`, raw nginx snippets, #747; it also carries 0.2.1's
first-ship backup fix from #746, which was not published on its own) was published on
2026-12-05 UTC from main `b5b36472`. The seed matched the inventory and was trimmed to deploy
(sha256 `3daa995f…939d`). The first attempt (credential 72, revoked) got HTTP 500 from nginx:
`open() "/var/lib/nginx/body/…" failed (13: Permission denied)`. The workers run as
`www-data`, but `body/`, `fastcgi/`, `scgi/`, `uwsgi/` and the top of `proxy/` still belonged
to `nobody`, the package's default. That broke large request bodies on every site on the host.
They were given to `www-data`, after which a 200 KB upload reached Pheint. The retry, after a
fresh verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-05-174008-pre-deploy-0.3.0-retry`), used
credential 73 (30 minutes, `publish:deploy`, revoked afterwards, local file shredded) and
published. `tools/verify_registry_launch.d6` passed for all 32 public cuts.

The 2.0.1 release (tag `v2.0.1`, main `0c3bac8c`, 2026-12-06 UTC) changed no cut, so nothing
was published. `tools/verify_registry_launch.d6` passed for all 32 public cuts afterwards.

`deploy` 0.4.0 (#754: `ship` stops on secrets or `/etc/NAME/NAME.env` readable by others,
group-writable or not root's; whole-name certificate checks; one-line unit and nginx values; no
`@` at the start of a `[[check]] post` body) was published on 2026-12-07 UTC from main `ce0155f0` after a
verified snapshot (`~/diamond-registry-backups/cutbackup-2026-12-06-203322-pre-deploy-0.4.0`). The
seed matched the inventory and was trimmed to deploy (sha256 `f971ea21…4bc4`). Credential 74
(30 minutes, `publish:deploy`) was revoked afterwards and its local file shredded.
`tools/verify_registry_launch.d6` passed for all 32 public cuts.

`arel` 0.35.12 and `mjolnir` 0.5.1 (#756: transactions and migrations on MySQL and MariaDB turn
autocommit off and on instead of preparing `BEGIN`; arel's `count` names its derived table; mjolnir
names its own `Migrations` and `Transactions` in full, so apps with top-level modules of those names
work on d6 2.0.0) were published on 2026-12-07 UTC from main `1dd3aadb`, arel first. No snapshot was
taken first: the publish only added versions. Credential 75 (30 minutes, `publish:arel` and
`publish:mjolnir`) was issued with `systemd-run` inside the unit's `DynamicUser` sandbox, because
`/var/lib/diamond-registry` is a StateDirectory symlink into the root-only `/var/lib/private`, which
`runuser` cannot reach. It was revoked afterwards and its local file shredded.
`tools/verify_registry_launch.d6` passed for all 32 public cuts.

`mjolnir` 0.6.0, `heimdall` 0.1.5, `rack` 0.3.0 and `registry` 0.3.8 (#758, gaps found building the
Bitter dogfood app: rack's `Router`; mjolnir's `Repo#count_by`, `count` ignoring limit and offset,
and primary-key constraints matched on MySQL and MariaDB; heimdall and registry accept mjolnir 0.6)
were published on 2026-12-09 UTC from main `04586097`, in that order, after a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-09-052453-pre-rack-0.3.0`). The seed matched the
inventory and was trimmed to those four cuts. Credential 76 (30 minutes, `publish:mjolnir`,
`publish:heimdall`, `publish:rack` and `publish:registry`) was issued with
`tools/deploy_registry.sh run`, which worked this time without `systemd-run`. It was revoked
afterwards and its local file shredded. `tools/verify_registry_launch.d6` passed for all 32 public cuts.

`redis` 0.3.0 (#759, `lmove`, `blmove`, `blpop` and `brpop`, found building the sluice job-queue
example app) was published on 2026-12-10 UTC from main `e1c47fab` (archive sha256
`af1a1871b21846e029aac82a17b98f40292895406ee7646534e4056ee3e72b83`), after a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-10-000952-pre-redis-0.3.0`). The seed matched the
inventory and was trimmed to redis. Credential 77 (30 minutes, `publish:redis`) was issued with
`tools/deploy_registry.sh run`, revoked afterwards, and its local file shredded.
`tools/verify_registry_launch.d6` passed for all 32 public cuts.

The 2.1.0 release (tag `v2.1.0`, main `6e9639ce`, 2026-12-10 UTC) published redis 0.3.0 (above);
its other cut releases since 2.0.1 were published earlier.

`deploy` 0.5.0 (#761, `[binary]`: backends shipped as standalone `d6 build` programs, with no d6
on the host) was published on 2026-12-10 UTC from main `e05d3c89` (archive sha256
`c525e58cce50a93d1ad1fa0fee4e82d1eb84a95e70abeaee3bab9e67966027e6`), after a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-10-013722-pre-deploy-0.5.0`). The seed matched the
inventory and was trimmed to deploy. Credential 78 (30 minutes, `publish:deploy`) was issued with
the deploy cut's `run`, revoked afterwards, and its local file shredded.
`tools/verify_registry_launch.d6` passed for all 32 public cuts.

`mjolnir` 0.7.0, `heimdall` 0.1.6, `registry` 0.3.9, `rack` 0.4.0, `div` 0.4.0, `redis` 0.4.0 and
`live` 0.2.0 (#763, gaps found building the Bitter, sluice and ballot example apps: mjolnir's
`Repo#upsert`, redis `watch`/`unwatch`, live on MySQL and MariaDB, `charset=utf-8` on text
responses from rack and div; heimdall and registry accept mjolnir 0.7) were published on
2026-12-10 UTC from main `e87e6e1d`, after a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-10-153953-pre-pr763-cuts`). The seed matched the
inventory and was trimmed to those seven cuts. Credential 79 (30 minutes, `publish:` scopes for
the seven cuts) was issued with `tools/deploy_registry.sh run`, revoked afterwards, and its local
file shredded. `tools/verify_registry_launch.d6` passed for all 32 public cuts. Archive sha256:

- mjolnir 0.7.0 `5a605b6f1d9b9002dc605ccb0d9ec9cc81e4c34a6d2409323e532a3e49d2ff1a`
- heimdall 0.1.6 `9179e2e303990ff46689c4b3210983e374cf7cb91e469eec5efefbaca618e6cb`
- registry 0.3.9 `320a4fe1937b747d4245aabdbce3466ed44aa32fe4926d1e058fff765e9f09cd`
- rack 0.4.0 `91ffaae5ac90646a691b92817cd2959918d772de9411d0c116328c07764b1010`
- div 0.4.0 `8ab18cd4a53e6e31de7817bea2d9451754d9860bc49e3925db92f8e44df5702d`
- redis 0.4.0 `149ea4588bdb8abc1e64bf9fadbff99ea35cf03848abfb3435be80aeba568fce`
- live 0.2.0 `0397e78b42868b1116a16763d758b754c365bf246906ce17cb31b81f4683a3e7`

The 2.2.0 release (tag `v2.2.0`, main `79369e9a`, 2026-12-11 UTC) published no cuts: its cut
releases since 2.1.0 (deploy 0.5.0 and the seven from #763) were published earlier.

The 2.3.0 release (tag `v2.3.0`, main `b6d2a167`, 2026-12-11 UTC) published no cuts: none changed
since 2.2.0.

`graphql` 0.4.2 (`GraphQL::Endpoint.log_fields`) and `heimdall` 0.2.0 (`Heimdall::RequestLimits`
and the `request_*`/`write_*` default policies) (#776, extracted from the four applications)
were published on 2026-12-12 UTC from main `1ae5b9c1`, after a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-12-085237-pre-graphql-heimdall`). The seed matched
the inventory and was trimmed to those two cuts. Credential 81 (30 minutes, `publish:graphql`
and `publish:heimdall`) was issued with `tools/deploy_registry.sh run`, revoked afterwards, and
its local file shredded. `tools/verify_registry_launch.d6` passed for all 32 public cuts.
Archive sha256:

- graphql 0.4.2 `ec8792ecc6a30b2cd7c810eced65456ef27f3a8ac8ac1c29d3d691ab8d5b0445`
- heimdall 0.2.0 `6829d88d24edb76e945fcaa8cd4186b3601aed5760b7826f822e5895c0dbc818`

`deploy` 0.5.1 (#771: a `[binary]` build from a d6 2.3.0 or newer package installs no compiler or
development packages in its container) was published on 2026-12-11 UTC from main `fddd8605`
(archive sha256 `984d66e44d74fe9ea4fb2b250c44d0b2037a53753fb31dbf310797bb79c4eb44`), after a
verified snapshot (`~/diamond-registry-backups/cutbackup-2026-12-11-180420-pre-deploy-0.5.1`). The
seed matched the inventory and was trimmed to deploy. Credential 80 (30 minutes,
`publish:deploy`) was issued with `tools/deploy_registry.sh run`, revoked afterwards, and its
local file shredded. `tools/verify_registry_launch.d6` passed for all 32 public cuts.

The 2.4.0 release (tag `v2.4.0`, main `745e91fd`, 2026-12-13 UTC) published no cuts: its cut
releases since 2.3.0 (graphql 0.4.2, heimdall 0.2.0, deploy 0.5.1) were published earlier.

`window` 0.1.0 (new: desktop windows showing a web page that calls d6, #787; its helper ships as
the `d6-lang-window` package, #789) was published on 2026-12-14 UTC from main `52ce6d05`
(archive sha256 `56a21e41574f4dba1343551d641fc4b67d11ec447d5fb6070399602623700628`), after a
verified snapshot (`~/diamond-registry-backups/cutbackup-2026-12-14-215932-pre-window`). The seed
matched the inventory and was trimmed to window. Credential 82 (30 minutes, `publish:window`) was
issued with `tools/deploy_registry.sh run`, revoked afterwards, and its local file shredded.
`tools/verify_registry_launch.d6` passed for all 33 public cuts.

`registry` 0.4.0 (#791: stores and serves the new `experimental` and `requires` Cutfile keys) was
published on 2026-12-16 UTC from main `496a7336` (archive sha256
`990a0e5a120698e4259801fcb43f2f7ac13b7392bd0d48a8ca7ac4117a9af760`), after a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-16-233056-pre-registry-0.4.0`). The seed matched
the inventory and was trimmed to registry. Credential 83 (30 minutes, `publish:registry`) was
issued with `tools/deploy_registry.sh run`, revoked afterwards, and its local file shredded.
`tools/verify_registry_launch.d6` passed for all 33 public cuts. The service was not redeployed:
its verifier, `bin/facet` from the d6 2.4.0 package, rejects the new keys, so a cut that uses
them (`ffi`) can be published only after the registry ships with the 2.5.0 package.

`ffi` 0.1.0 and `gtk4` 0.1.0, the first cuts that require FFI (both experimental), were published
on 2026-12-19 UTC from main `c640bcd4`, once the registry ran the 2.5.0 package: `ffi` sha256
`de1382eb7178ea5e7b35ddbca99fc89afc783088ad22cd678adc6d0a6c8c791f`, `gtk4` sha256
`a7261d03b445d1d7708d7545b66f023afa1b66d41f0a6e9b5e908c52a46641b5`. The steps were those in
`docs/registry-release-plan.md` ("Cuts requiring FFI"), after a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-19-172735-pre-ffi-gtk4`). The seed came from an FFI build
(`build-ffi`) with `--selection applications/registry/ffi-cuts.json` and matched
`docs/registry-ffi-inventory.json`. Credential 84 (30 minutes, `publish:ffi,publish:gtk4`) was
revoked afterwards and its local file shredded. `tools/verify_registry_launch.d6` passed for all 33
public cuts, and for both FFI cuts with the FFI-enabled facet and d6. Against the live registry, a
standard facet refuses `gtk4` ("requires a d6 built with FFI (make FFI=1)", exit 70). An FFI-enabled
facet installs `gtk4` and `ffi`, with a note that each is experimental.

`ffi` 0.1.1 and `gtk4` 0.1.1 (#795: a callback may free itself during its last call; gtk4 forms
disconnect and free their button callbacks) were published on 2026-12-19 UTC from main `cb8efabd`
the same way: `ffi` sha256 `48f5eac4fcf415a9da9bd985c62d5b905ac7942b216016d3b4df857584eaa2e5`, `gtk4` sha256
`8dd6d4ab8682e7a2827dbd2f700acdc57948419e96408138d85b7c0699273ab8`, after a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-19-184112-pre-ffi-gtk4`). Credential 85 (30 minutes,
`publish:ffi,publish:gtk4`) was revoked afterwards and its local file shredded. `tools/verify_registry_launch.d6`
passed for all 33 public cuts and, with the FFI-enabled facet and d6, for both FFI cuts.

`mjolnir` 0.7.1 (#797: `Query#select` subqueries, `Repo#pluck`, expression `update` for `upsert`) was
published on 2026-12-19 UTC from main `b86bdb04` with `~/diamond-registry-backups/publish_cuts.sh`:
sha256 `ee69fb8e8b6486464bccacdead06fb4d09741d83c440f1e9969e50c0fde618b4`, after a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-19-202512-pre-mjolnir`). Credential 86 (30 minutes,
`publish:mjolnir`) was revoked afterwards and its local file shredded. `tools/verify_registry_launch.d6`
passed for all 33 public cuts.

`mjolnir` 0.7.2 (#798: `Migrations.column?` reads the catalog, so a migration that adds a column works on
PostgreSQL) was published on 2026-12-19 UTC from main `9aa1cb9e` with `publish_cuts.sh`: sha256
`769025913fe5a22f15fbc649b88543fd282dd17037cf70a0de17c873367a2e4b`, after a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-19-205345-pre-mjolnir`). Credential 87 (30 minutes,
`publish:mjolnir`) was revoked afterwards and its local file shredded. `tools/verify_registry_launch.d6`
passed for all 33 public cuts.

`mjolnir` 0.7.3 (#800: `Mjolnir::Table` portable DDL, `Migrations.add_column` / `index?` / `missing_columns`) was
published on 2026-12-19 UTC from main `63d71cc1` with `publish_cuts.sh`: sha256
`9a426d87e1344dbf99f309b02f28d1682a67354a59c697d800d9dac42f273a6e`, after a verified snapshot
(`~/diamond-registry-backups/cutbackup-2026-12-19-223215-pre-mjolnir`). Credential 88 (30 minutes,
`publish:mjolnir`) was revoked afterwards and its local file shredded. `tools/verify_registry_launch.d6`
passed for all 33 public cuts. The same PR's MySQL/MariaDB statement-reset fix is in the runtime and
reaches the registry service with the next d6 release.

On 2026-12-20 UTC we published `mjolnir` 0.7.4 from main `8ec1c388` (#804, per-table character sets
on MySQL and MariaDB). The archive SHA-256 was
`14df79ec65f73ead2965b8f190001d7e61ee3dd56d151e845aaf87dafdcaf78b`.
The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-20-073819-pre-mjolnir`). We shredded the local file
and revoked credential 89 (30 minutes, `publish:mjolnir`) immediately after publication.
`tools/verify_registry_launch.d6` verified all 33 public cuts, including a locked reinstall.

On 2026-12-20 UTC we published `arel` 0.35.13 and `mjolnir` 0.7.5 from main `23978b2f` (#806: `Arel.function`
binds plain arguments instead of writing a String into the SQL, arithmetic and ordering on functions and scalar
subqueries, `Repo#insert_or_ignore`, multi-field `pluck`, `Repo#rows`) with `publish_cuts.sh`. The archive SHA-256s
were `656382c19ce59921cd75b541dfca6a4173c0c547bd85aae2ddc4091f2f9675a8` (arel) and
`f2f28cc9509d4c07980cd9bad57a67e33ed8a9da1950748eca14f1f19f782fc2` (mjolnir). The pre-publication snapshot passed
restore verification (`~/diamond-registry-backups/cutbackup-2026-12-20-091129-pre-arel-mjolnir`). We shredded the
local file and revoked credential 90 (30 minutes, `publish:arel,publish:mjolnir`) immediately after publication.
`tools/verify_registry_launch.d6` verified all 33 public cuts, including a locked reinstall.

On 2026-12-20 UTC we published `gtk4` 0.2.0 from main `68bf9a1c` (#807: rows, scrolling lists, check boxes,
`remove`, `click`) with `publish_cuts.sh --ffi`. The archive SHA-256 was
`456f5f4cfb0204aaf09d89bef3d0ffb7a63b49b90f7662d17616ce84846bec28`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-20-172423-pre-gtk4`). We shredded the local file and
revoked credential 91 (30 minutes, `publish:gtk4`) immediately after publication. `tools/verify_registry_launch.d6`
verified all 33 public cuts and both FFI cuts, including a locked reinstall.

On 2026-12-20 UTC we published `gtk4` 0.3.0 from main `6b90d44e` (#808: text areas, shortcuts, `on_close`, timers,
`confirm` / `open_file` / `save_file` dialogs) with `publish_cuts.sh --ffi`. The archive SHA-256 was
`ec4d34cfa15c858cb1f33ff402bad180df0bd74e994e3e9985e148be8ab46d51`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-20-180958-pre-gtk4`). We shredded the local file and
revoked credential 92 (30 minutes, `publish:gtk4`) immediately after publication. `tools/verify_registry_launch.d6`
verified all 33 public cuts and both FFI cuts, including a locked reinstall.

On 2026-12-21 UTC we published `heimdall` 0.2.1 from main `076e2b2b` (#811: rate limits judged over a sliding
window, real lockout waits) with `publish_cuts.sh`. The archive SHA-256 was
`edd3f3ea06486f29d41a76b56e637c8e030b228b477b358fe9367f942eaaff51`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-21-035601-pre-heimdall`). We shredded the local file and
revoked credential 93 (30 minutes, `publish:heimdall`) immediately after publication. `tools/verify_registry_launch.d6`
verified all 33 public cuts, including a locked reinstall.

On 2026-12-22 UTC we published `terminal` 0.2.0 and the new `terminal_paint`, `terminal_widgets` and
`terminal_markdown` 0.1.0 from main `8c4c680e` (#818: ports of Charm's Lip Gloss, Bubbles and Glamour, and mouse
input in `terminal`) with `publish_cuts.sh`. The archive SHA-256s were
`c940819d377cf005faa3b9ff3614467a7e6d85e35d4ad255f7933f96650dd139` (terminal),
`aec78b1273a07c4e805dc3cdf701bc9632bb9343561bc1884a801dd7ebb10a23` (terminal_paint),
`c09538c1afed644e5e9fc375d8ae6c755324d1c3f9bba917df1f287db1424db3` (terminal_widgets) and
`a7d5e39827965e21fd8874b96b97c6f3e23b87f3884407269ee2e5eeefcfb6a1` (terminal_markdown). The pre-publication
snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-22-211513-pre-terminal-terminal_paint-terminal_widgets-terminal_markdown`).
We shredded the local file and revoked credential 96 (30 minutes, one `publish:` scope per cut) immediately after
publication. `tools/verify_registry_launch.d6` verified all 38 public cuts, including a locked reinstall.

On 2026-12-22 UTC we published `terminal_paint` 0.2.0 from diamond-language/legbracelet main `abca3717`
(legbracelet#24: the rest of Lip Gloss, including layers, hyperlinks, underline styles and gradients). It was the first cut
published from another repository (`publish_cuts.sh --repo ../legbracelet`, after #819). The archive SHA-256
was `b88891c06137c5b3723f849744c90d1ff06d1ad40863d9db2059fd184dadedeb`. The pre-publication snapshot passed
restore verification (`~/diamond-registry-backups/cutbackup-2026-12-22-220706-pre-terminal_paint`). We shredded the local file and revoked
credential 97 (30 minutes, `publish:terminal_paint`) immediately after publication. `tools/verify_registry_launch.d6`
verified d6's 35 public cuts, including a locked reinstall. The check of legbracelet's inventory reports
terminal_paint as differing until the other two cuts are bumped. terminal_widgets and terminal_markdown 0.1.0
require `^0.1.0`, so a lock holding all three resolves terminal_paint 0.1.0. Their next versions widen the range.

On 2026-12-22 UTC we published `terminal` 0.3.0 from d6 main `70d68e20` (#820: Alt keys, bracketed paste, focus
reports and modifier keys). The archive SHA-256 was
`ebe89adc225ab8e1e3de8c6184537299006f3315c5425a02401c9d91be2b1ae9`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-22-223034-pre-terminal`). We shredded the local file and
revoked credential 98 (30 minutes, `publish:terminal`) immediately after publication. `tools/verify_registry_launch.d6`
verified d6's 35 public cuts, including a locked reinstall.

On 2026-12-22 UTC we published `terminal_widgets` 0.2.0 and `terminal_markdown` 0.2.0 from diamond-language/legbracelet
main `4c85b17` (legbracelet#25, the rest of Bubbles; legbracelet#26, the rest of Glamour). Both now require
terminal_paint `^0.2.0`. The archive SHA-256s were
`e837e817e9e1c777e71253525f42c99274ea494c0c4e6c308501f287cbeaac32` (terminal_widgets) and
`851017bc6c288d29e4d95fb6d55e450b3274de4c6ad4093e089bc6f41f398eea` (terminal_markdown). The pre-publication snapshot
passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-22-223408-pre-terminal_widgets-terminal_markdown`). We shredded the local
file and revoked credential 99 (30 minutes, one `publish:` scope per cut) immediately after publication.
`tools/verify_registry_launch.d6` verified d6's 35 public cuts and legbracelet's 3, each including a locked reinstall,
so the terminal_paint mismatch noted above is resolved.

On 2026-12-22 UTC we published the new cut `terminal_program` 0.1.0 from diamond-language/legbracelet main `446bc0c`
(legbracelet#27: Bubble Tea's runtime, on terminal 0.3.0). The archive SHA-256 was
`3ca20a7fe0dc2b9b4a2927ef26ae2019658fc30f0d6854885161606e9212abf7`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-22-224911-pre-terminal_program`). We shredded the local file
and revoked credential 100 (30 minutes, `publish:terminal_program`) immediately after publication.
`tools/verify_registry_launch.d6` verified d6's 35 public cuts and legbracelet's 4, each including a locked reinstall.

On 2026-12-22 UTC we published `terminal_program` 0.2.0 from diamond-language/legbracelet main `10435aa`
(legbracelet#28: terminal answers, Kitty keyboard events and cursors in views). The archive SHA-256 was
`1bf1ddf874545c92c1b6af87b6987ac70027edaf33cf1d7cc2d1962ea5e6d6cc`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-22-230212-pre-terminal_program`). We shredded the local file
and revoked credential 101 (30 minutes, `publish:terminal_program`) immediately after publication.
`tools/verify_registry_launch.d6` verified d6's 35 public cuts and legbracelet's 4, each including a locked reinstall.

On 2026-12-22 UTC we published `terminal_program` 0.3.0 from diamond-language/legbracelet main `625b139`
(legbracelet#29: images over Kitty, iTerm2, Sixel and half blocks, and desktop notifications). The archive SHA-256 was
`189a452a9a59d09f24f0064e3ed684ea3b4e3361475509203547221ac613c2b9`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-22-230842-pre-terminal_program`). We shredded the local file
and revoked credential 102 (30 minutes, `publish:terminal_program`) immediately after publication.
`tools/verify_registry_launch.d6` verified d6's 35 public cuts and legbracelet's 4, each including a locked reinstall.

On 2026-12-22 UTC we published `terminal_widgets` 0.3.0 from diamond-language/legbracelet main `4303201`
(legbracelet#30: the spinner, stopwatch, timer and progress bar tick through the terminal_program runtime; it now
depends on terminal_program `^0.3.0`). The archive SHA-256 was
`5ae0445756fc906bb8b1d2a1e02e8f4616186f9508ca180a02e58f8895a96b25`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-22-231442-pre-terminal_widgets`). We shredded the local file
and revoked credential 103 (30 minutes, `publish:terminal_widgets`) immediately after publication.
`tools/verify_registry_launch.d6` verified d6's 35 public cuts and legbracelet's 4, each including a locked reinstall.
That closes every Charm parity ticket (legbracelet #1-#23).

On 2026-12-23 UTC we published `terminal_program` 0.3.1 from diamond-language/legbracelet main `75e130e`
(legbracelet#31). The archive SHA-256 was
`bfd536ee7848beb81ac0e72d021090d1d0d739ada76fe48e222467741bd764d2`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-23-023323-pre-terminal_program`). We shredded the local file
and revoked credential 104 (30 minutes, `publish:terminal_program`) immediately after publication.
`tools/verify_registry_launch.d6` verified d6's 35 public cuts and legbracelet's 4, each including a locked reinstall.

On 2026-12-23 UTC we published `terminal_forms` 0.1.0, a port of Charm's Huh, with `terminal_paint` 0.2.1,
`terminal_program` 0.3.2 and `terminal_widgets` 0.3.1 from diamond-language/legbracelet main `173a4a8` (legbracelet#37).
The archive SHA-256s were:

- `terminal_paint` `2016add187fd93f1139976030d7d90adfca8100e219ebf4356cbc4909c40c877`
- `terminal_program` `ac910a8abdeb88b8610f53188c9936220309e832be6d706c9d48c512819e63d6`
- `terminal_widgets` `e40f99dd9eb7c32b06710862e63290c367de346888b971f67357d74ebffa1f19`
- `terminal_forms` `56f6c0a861621170dcd0f031e635a075c5bd49ced4c82df396309dc07de841ed`

The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-23-024850-pre-terminal_paint-terminal_program-terminal_widgets-terminal_forms`).
We shredded the local file and revoked credential 105 (30 minutes, publishing those four cuts) immediately after
publication. `tools/verify_registry_launch.d6` verified d6's 35 public cuts and legbracelet's 5, each including a
locked reinstall.

On 2026-12-23 UTC we published `terminal_motion`, `terminal_log` and `terminal_cli` 0.1.0, ports of Charm's Harmonica,
Log and Fang, with `terminal_widgets` 0.3.2 from diamond-language/legbracelet main `d35a4e8` (legbracelet#38). The
archive SHA-256s were:

- `terminal_motion` `0385581be3ad9b71f45b92b7783bd8727538bb535111cc1d6e328ea53cb57bb2`
- `terminal_log` `1c2878863bc108fa0141e76b02cdcc751efc933319cc4a3c9b48f0dab9306424`
- `terminal_cli` `9751c933f76603ba4fac546494ca48022c6ea98a19641fe87f769f407ffba5e5`
- `terminal_widgets` `b831be9f62175d2411889e851f6fbc673679489655960eafd4b16ad0a0596d80`

The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-23-025709-pre-terminal_motion-terminal_log-terminal_cli-terminal_widgets`).
We shredded the local file and revoked credential 106 (30 minutes, publishing those four cuts) immediately after
publication. `tools/verify_registry_launch.d6` verified d6's 35 public cuts and legbracelet's 8, each including a
locked reinstall.

On 2026-12-23 UTC we published `terminal_ssh` 0.1.0, a port of Charm's Wish, with `terminal_log` 0.1.1 and
`terminal_program` 0.3.3 from diamond-language/legbracelet main `8263084` (legbracelet#39). The archive SHA-256s
were:

- `terminal_log` `1b3cc22926a218c9eb61137bb5703162880e45079ebde2b2b3a0e27f3551f8d4`
- `terminal_program` `ef08c128af3b2619e968ced1f88987dcb4fc717d3b8c03dd28b32ef4f3d8163f`
- `terminal_ssh` `a11934cf667a140e98f09da10ef4f5f2038b5dbf98d1e3c0e24c63d2a886d266`

The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-23-031814-pre-terminal_log-terminal_program-terminal_ssh`). We shredded
the local file and revoked credential 107 (30 minutes, publishing those three cuts) immediately after publication.
`tools/verify_registry_launch.d6` verified d6's 35 public cuts and legbracelet's 9, each including a locked reinstall.
That completes the ports of Charm's libraries.

On 2026-12-23 UTC we published `terminal` 0.3.1 and `gremlin` 0.5.17 from d6 main `509079d9` (#825), then
`terminal_program` 0.3.4 from diamond-language/legbracelet main `051b094` (legbracelet#40). The archive SHA-256s were:

- `terminal` `3446f831e8b0a068c60f87e39e143ccb1442c7723ebf508e31b672def4d5bd3b`
- `gremlin` `435371cf5d0b54dfb9fb940680601a148112cf7ca6bcdcb67ab23f6df26c01a5`
- `terminal_program` `e9af868c6f4fd4712298d0cfa0ee5916853753674aee2932ae578dec40354197`

The pre-publication snapshots passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-23-051118-pre-terminal-gremlin` and
`cutbackup-2026-12-23-051249-pre-terminal_program`). We shredded the local files and revoked credentials 108 and 109
(30 minutes each, publishing only those cuts) immediately after publication. `tools/verify_registry_launch.d6`
verified d6's 35 public cuts and legbracelet's 9, each including a locked reinstall.

On 2026-12-23 UTC we published `calls` 0.2.0 from d6 main `dba5a39c` (#827). The archive SHA-256 was
`d7a88b86b5e6f4b39a06444999cb1b4016e6c0410dbd6994a2c4c5ec9e12de47`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-23-070251-pre-calls`). We shredded the local file and
revoked credential 110 (30 minutes, publishing only that cut) immediately after publication.
`tools/verify_registry_launch.d6` verified all 35 public cuts, including a locked reinstall.

On 2026-12-24 UTC we published `calls` 0.2.1 and `heimdall` 0.2.2 from d6 main `43543cd2` (#828). The archive SHA-256s
were:

- `calls` `4b2b3ecef0856d370268d610ad013f95700e1240a19816bbf98bfa83911335ba`
- `heimdall` `eddff308711cd49a484712fbc6b7dbe59916a97038f1dac536018faabad5c6a6`

The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-24-031241-pre-calls-heimdall`). We shredded the local file and revoked
credential 111 (30 minutes, publishing only those two cuts) immediately after publication.
`tools/verify_registry_launch.d6` verified all 35 public cuts, including a locked reinstall.

On 2026-12-24 UTC we published `terminal_program` 0.3.5 from diamond-language/legbracelet main `d9fdb04` (legbracelet#41:
pictures in the text of a view, JPEG and GIF). The archive SHA-256 is
`68e23743ea1d95c009be60635c0c395aa090f33f92970b1cb88358a3c614c365`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-24-050845-pre-terminal_program`). We shredded the local file
and revoked credential 112 (30 minutes, publishing only this cut) immediately after publication.
`tools/verify_registry_launch.d6` verified d6's 35 public cuts and legbracelet's 9, including a locked reinstall.

On 2026-12-24 UTC we published `stealth` 0.1.0 from d6 main `13790e5d` (#830), its first release. The archive SHA-256 is
`68f884145687151d996a64e5984cda79eadd7bc4c0d2b3a279a8452d8f792e7d`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-24-062159-pre-stealth`). We shredded the local file and
revoked credential 113 (30 minutes, publishing only this cut) immediately after publication.
`tools/verify_registry_launch.d6` verified all 36 public cuts, including a locked reinstall.

On 2026-12-24 UTC we published the first releases of `sqlite3`, `postgresql` and `mysql`, 1.0.0, from d6 main `67692301`
(#833). They are for d6 2.x only (`>=2.0.0 <3.0.0`) and use its built-in drivers. The archive SHA-256s were:

- `sqlite3` `6321ad1a640fce45afc52d2143a793cee85ae5ddb9b6fc085cc9fa43913fa9bc`
- `postgresql` `297502305d316b32421023b6afb98b1d24eb4cebd9b3ef9e859df4cbedbc6018`
- `mysql` `a6050dc2c39f75923b43448bf226492099002e42191384368c771290760b444c`

The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-24-230750-pre-sqlite3-postgresql-mysql`). We shredded the local file and
revoked credential 114 (30 minutes, publishing only those three cuts) immediately after publication.
`tools/verify_registry_launch.d6` verified all 39 public cuts, including a locked reinstall.

On 2026-12-25 UTC we published the cuts for d6 3.0.0-rc1 from branch `3.0-prep` `08e15e2c` (#831), not from `main`. `main` still has
the versions before them, so its next release of any of these must have a higher number. `ffi`, `sqlite3`, `postgresql`,
`mysql` and `gtk4` need d6 `>=3.0.0`; d6 2.x keeps getting their earlier releases. The other five also run on 2.x: the four
apps' backend tests pass with them on d6 2.6.0. The archive SHA-256s were:

- `ffi` 1.0.0 `d6a43e2b7e1986769b8336480e3b5b1b544cbaa76ed5d60a04028992c13306e4`
- `sqlite3` 1.1.0 `b7b901f54eba24d35b629a624eeedf23d752c88fda11e25bc8a6e05951cfeed1`
- `postgresql` 1.1.0 `161e16f77f2c8e1f4f537bcaf604ae525b7088a45c0cf63a286bb682efe45c82`
- `mysql` 1.1.0 `17a3328ed0ad83e079d0ad4a545da3afd7b41aa0001219f61de3974f1289e9c2`
- `arel` 0.35.14 `d348de42ba6434840f4577dac6d0c8ffaaa766094d168eb111c73190b010d3e7`
- `database_config` 0.2.7 `aaf463d91e8df6953a37474ba88a81d8d51e5abe3c3e09f16da58252e3e389de`
- `mjolnir` 0.7.6 `dd7421ad9fcbb9321bf2d68b79e8a3d603d82835c71420ecd29ca96b730a5a79`
- `live` 0.2.1 `8f185b4d6f266abf93bf5a74cfe96b0508e1b24357bb91af458487a2640e7cfe`
- `calls` 0.2.2 `3be0e66ea69e83516547cd3c9b91aee43ee92cf84406d5a87a2681bbf73d4d6b`
- `gtk4` 0.4.0 `035c2173426b6ff348745ab5c7b3bb3db7f7343dc344de20e0e9ea713e911f8e`

The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-25-094016-pre-ffi-sqlite3-postgresql-mysql-arel-database_config-mjolnir-live-calls-gtk4`).
We shredded the local file and revoked credential 115 (30 minutes, publishing only those ten cuts) immediately after
publication. `tools/verify_registry_launch.d6` verified all 41 public cuts on 3.0, including a locked reinstall.

On 2026-12-25 UTC we published `terminal_program` 0.3.6 from diamond-language/legbracelet main `1097dae`
(legbracelet#42 and #43: pictures kept as packed bytes). The archive SHA-256 is
`f01f97a18ecae6438715b3e1d832f613c84ef3d694f0ba8d03be521ff3ea5e11`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-25-210211-pre-terminal_program`). We shredded the local file
and revoked credential 116 (30 minutes, publishing only this cut) immediately after publication.
`tools/verify_registry_launch.d6` verified legbracelet's 9 public cuts, including a locked reinstall. It fails for d6's
own cuts from `main`, whose inventory has the versions before the ones published from `3.0-prep` (`arel` 0.35.13, with
0.35.14 public).

On 2026-12-26 UTC we published `ui` 0.1.0 from d6 main `afdfe778` (#842), its first release. The archive SHA-256 is
`82d63d32a9562e3657cbf0ace305433304bd7e0ba2c578f08b412feb28aa0589`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-26-020410-pre-ui`). We shredded the local file and revoked
credential 117 (30 minutes, publishing only this cut) immediately after publication. The archive was verified after
upload, and a clean `facet install` of it matched. `tools/verify_registry_launch.d6` still stops at `arel` when run from
`main`, for the reason above.

On 2026-12-26 UTC we published `calls` 0.3.0 from d6 `3.0-prep` `1f4a7212` (#843). The archive SHA-256 is
`79073a11ccbdd256229072dc0acd1e63e6a3ec52f00ee47652724ea92fbf9c16`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-26-033356-pre-calls`). We shredded the local file and
revoked credential 118 (30 minutes, publishing only this cut) immediately after publication.
`tools/verify_registry_launch.d6` verified the 41 public cuts `3.0-prep` lists, including a locked reinstall.

On 2026-12-26 UTC we published `calls` 0.4.0 from d6 `3.0-prep` `93ab17ad` (#844). The archive SHA-256 is
`162bc41c0eedc7b5c3fddfabc8aec06e545f004291e2bdd22e03e5295a4fd3d9`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-26-041241-pre-calls`). We shredded the local file and
revoked credential 119 (30 minutes, publishing only this cut) immediately after publication.
`tools/verify_registry_launch.d6` verified the 41 public cuts `3.0-prep` lists, including a locked reinstall.

On 2026-12-26 UTC we published `ui` 0.1.1 from d6 main `ab1f88a0` (#845). The archive SHA-256 is
`12b15e7ad12f6a340fcac7165a9e4b322badaecbdf5a46806995484aca5e19f4`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-26-131743-pre-ui`). We shredded the local file and revoked
credential 120 (30 minutes, publishing only this cut) immediately after publication. The archive was verified after
upload. `tools/verify_registry_launch.d6` still stops at `arel` when run from `main`, for the reason above.

On 2026-12-26 UTC we published `logger` 0.6.4, `graphql` 0.4.3 and `deploy` 0.5.2 from d6 main `010ba39b` (#846). The archive
SHA-256s are `85b2e97692f8b178b03d9a4a1e8a382d488e5d04f5443a5260016eb9941a765a`,
`7f720659c8ca3c8377d15bf46013d45f7d45e729dc52323ec38eb4f60cbf0589` and
`0983d431bff4ccfc9cb2a7de875cc077ecf5b2393740ce66237083a5fbf92aea`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-26-145017-pre-logger-graphql-deploy`). We shredded the local file and revoked credential 121
(30 minutes, publishing only these cuts) immediately after publication. The archives were verified after upload.
`tools/verify_registry_launch.d6` still stops at `arel` when run from `main`, for the reason above.

On 2026-12-26 UTC we published `logger` 0.6.5 from d6 main `c61bb97c` (#847). The archive SHA-256 is
`a87bbee88b7890c6e3de131e70ce0e1ae27890f137ad0252add6b74025544f87`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-26-211346-pre-logger`). We shredded the local file and revoked
credential 122 (30 minutes, publishing only this cut) immediately after publication. The archive was verified after
upload. `tools/verify_registry_launch.d6` still stops at `arel` when run from `main`, for the reason above.

On 2026-12-27 UTC we published `opentelemetry` 0.1.0 (new), `logger` 0.6.6 and `graphql` 0.4.4 from d6 main `0366f9fe` (#848).
The archive SHA-256s are `9a870eff41d55075b017f2521b93f5bbfd75d10ecf8b8c70e7a1516b82acdb12`,
`1e16b6879b157c02fe7fa4d96fdc7347af1b405bf1f25414b1ac65aced68b2ed` and
`49038966961818057f0bbfa1b08db2c2fdbfffd2cf6a24b8ba85546162c119eb`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-27-030150-pre-logger-graphql-opentelemetry`). We shredded the local
file and revoked credential 123 (30 minutes, publishing only these cuts) immediately after publication. The archives were
verified after upload. `tools/verify_registry_launch.d6` still stops at `arel` when run from `main`, for the reason above.

On 2026-12-27 UTC we published `opentelemetry` 0.1.1 from d6 main `b15051be` (#849). The archive SHA-256 is
`cc8b2b34afbcdbb7ddb340910f833fb047b92193911fc8f55c9e69f8e5bb72cc`. The pre-publication snapshot passed restore
verification (`~/diamond-registry-backups/cutbackup-2026-12-27-040303-pre-opentelemetry`). We shredded the local file and
revoked credential 124 (30 minutes, publishing only this cut) immediately after publication. The archive was verified after
upload. `tools/verify_registry_launch.d6` still stops at `arel` when run from `main`, for the reason above.

On 2026-12-27 UTC we published `logger` 0.6.7 and `opentelemetry` 0.1.2 from d6 main `0902237b` (#851). The archive SHA-256s are
`aed229197a467e277a6edddd976a648e5b4410241523672e7e8db427aa8b5af9` and
`57cba94ba7496a6af3f0d0f833b7206efb55accbe79bba77109d3e140e8fdd0e`. The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-27-043026-pre-logger-opentelemetry`). We shredded the local file and revoked
credential 125 (30 minutes, publishing only these cuts) immediately after publication. Both archives were verified after upload.
`tools/verify_registry_launch.d6` still stops at `arel` when run from `main`, for the reason above.

On 2026-12-27 UTC we published `opentelemetry` 0.2.0, `graphql` 0.4.5 and `deploy` 0.5.3 from d6 main `a287587e` (#852). The archive
SHA-256s are `36b6d0cd95b687e0efdb1db1966f8c1116d1a320d4ef5db6d8fb03a825d9241e`,
`c6ba8a28a80b0d1a7f332bdbe1a47f5cece7bbecc5cbd84b783bcd5470aa2d6b` and
`e4339660ae076fad499a4baf4033b1ed3333128e130e4d7f9313acc8641d6271`. The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-27-051656-pre-graphql-deploy-opentelemetry`). We shredded the local file and revoked credential 126 (30 minutes, publishing only these
cuts) immediately after publication. The archives were verified after upload. `tools/verify_registry_launch.d6` still stops at
`arel` when run from `main`, for the reason above.

On 2026-12-27 UTC we published `opentelemetry` 0.2.1 from d6 main `a1ecdd8d` (#853). The archive SHA-256 is
`c11afb762b48eb8c5165e9c83cad389c53494a40f3539ed4bb69050036178417`. The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-27-061115-pre-opentelemetry`). We shredded the local file and revoked credential
127 (30 minutes, publishing only this cut) immediately after publication. The archive was verified after upload.
`tools/verify_registry_launch.d6` still stops at `arel` when run from `main`, for the reason above.

On 2026-12-27 UTC we published `ui` 0.2.0 from d6 main `1b96d984` (#854). The archive SHA-256 is
`ef79e8b7517dde9ecb99839ecdc45da5f11ac10bc02d8d360b40341167a76aa8`. The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-27-073859-pre-ui`). We shredded the local file and revoked credential
128 (30 minutes, publishing only this cut) immediately after publication. The archive was verified after upload.
`tools/verify_registry_launch.d6` still stops at `arel` when run from `main`, for the reason above.

On 2026-12-28 UTC we published `deploy` 0.6.0 from d6 main `83f81db1` (#864). The archive SHA-256 is
`4cd93693f5d9c50cfbcb5f6a77781a419c454d99870f6ce1f18fbe91051e5505`. The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-28-010118-pre-deploy`). We shredded the local file and revoked credential
130 (30 minutes, publishing only this cut) immediately after publication. The archive was verified after upload, and
`tools/verify_registry_launch.d6` passed for all 43 public cuts.

On 2026-12-28 UTC we published `blobs` 0.2.0 and `heimdall` 0.3.0 from d6 main `5e60b13b` (#865). The archive SHA-256s are
`0ed1ce76525d4a9e2dbeb8d59601728cfb329fd39084ec6cd5e46d73a1adce3b` and
`b35379c0b69ce9d6942479df8d7a8c4bfb3df9c4f1467702a78072c25104d59f`. The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-28-034307-pre-blobs-heimdall`). We shredded the local file and revoked credential
131 (30 minutes, publishing only these cuts) immediately after publication. The archives were verified after upload, and
`tools/verify_registry_launch.d6` passed for all 43 public cuts.

On 2026-12-28 UTC we published the new cuts `accounts`, `app_scripts` and `graphql_server` 0.1.0, and `opentelemetry` 0.2.2, from
d6 main `a41b4044` (#866). The archive SHA-256s are, in that order,
`cc83137fbce2aedf06ab83b52361bd937e13097bd7be9059229099be51e4d165`,
`68c8a6e6a54f0baee887848e29996d4ae2962d004c026ee6665d8853fd008fde`,
`42bd5003ba431f06738dac04abc694124d48f038ca27d6af9c796f75ec35f630` and
`eeaa0ac10d3b0ffbe163ec8ca4eca517703a723897f9704babc797fb0c4484a1`. The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-28-043339-pre-accounts-app_scripts-graphql_server-opentelemetry`). We shredded the
local file and revoked credential 132 (30 minutes, publishing only these cuts) immediately after publication. The archives were
verified after upload, and `tools/verify_registry_launch.d6` passed for all 46 public cuts.

On 2026-12-28 UTC we published these cuts from d6 main `5bb945c0` (#867), with their archive SHA-256s:

- `http` 0.2.15: `446b6991b50c9a8a7363e0cf6a3abd6ebafbff93b4f5aafee3929dcad5de4489`
- `heimdall` 0.3.1: `53263b19150e65ddb4f5f9ff2d3a09fd51b40c597534add374a1249100541559`
- `stealth` 0.1.1: `801b3aae345f3492c26317b62157bd5570a06cff469e68f44c952d0778bf4f84`

The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-28-072410-pre-heimdall-http-stealth`). We shredded the local file and revoked credential
133 immediately after publication. All 46 public cuts resolved, matched their digests and loaded afterwards.

On 2026-12-28 UTC we published these cuts from d6 main `cedee974` (#868), with their archive SHA-256s:

- `blobs` 0.2.1: `fe843ddcf7789f74aabf2aa8ab65f3a802d1e6213a858ec3ed14390ad53b4821`
- `calls` 0.4.1: `af95350e5e83f2a95829cfe5c0f47608120941961fed505d0a38ffa545a7f9ec`
- `mysql` 1.2.0: `8928d2445c542eec1caa70d67b88e88570900b06ff2a7bad2b954798624b8306`
- `postgresql` 1.1.1: `6bbfb5caeda5ebddf4b0d21381c34fbc9dc26379edc6c87ef4eaf16bc0d2dc30`
- `deploy` 0.6.1: `258f4d148d0ff382095f5dc273a821ed60c010dc49817e800d1cae5fdb54aceb`
- `heimdall` 0.3.2: `b7501cf24329adbbc0a5bbb6f5141e1f074e09cd943c8a9bc922667596a99baf`
- `logger` 0.6.8: `d616563eaa4246a3c4f8e91fa464f3088ae014df1c41b40ef66246631fc9d32e`
- `live` 0.2.2: `65679bda0ff811826894dc4adb8f779d40f760894c4b3ff2490f2a695cb6aa20`
- `window` 0.1.1: `2a77d000d93e98ed6008c77d44e38997dfeae44d999da912d37cef01cd3d13fc`

The pre-publication snapshot passed restore verification
(`~/diamond-registry-backups/cutbackup-2026-12-28-075635-pre-heimdall-logger-blobs-live-calls-deploy-mysql-postgresql-window`). We shredded the local file and revoked credential
134 immediately after publication. All 46 public cuts resolved, matched their digests and loaded afterwards.
