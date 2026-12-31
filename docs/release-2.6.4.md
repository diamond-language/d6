# d6 2.6.4

2.6.4 is 2.6.3 with one security fix, in `JSON.parse`.

**If your program parses JSON that comes from outside, upgrade.** Releases 0.2.0 to 2.6.3 all have the bug. Your code
needs no change, but a program made with `d6 build` has to be built again.

## The fix

An object can repeat a key, as in `{"a": 1, "a": [1, 2, 3]}`. `JSON.parse` could then free the key while it was still
using it, if a garbage collection ran while the second value was being parsed. The result could hold wrong data, or
the program could read freed memory. A repeated key now gives the last value, as it was meant to.
See the [security advisory](https://github.com/diamond-language/d6/security/advisories/GHSA-cf39-crqv-8q6w).

## Also changed

Large documents parse faster, because garbage collections no longer revisit every array and object parsed so far.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v2.6.4).
