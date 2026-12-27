# d6 2.6.2

2.6.2 is 2.6.1 with one bug fixed, in the JIT.

**If you run with `DIAMOND_JIT=1`, upgrade.** The JIT is off unless you set that variable, and nothing
else changes.

## The fix

With the JIT on, a program ignored the signals it traps, such as `SIGTERM`, while it ran a compiled
loop. The handler waited until the loop ended, so a busy program could only be killed. Compiled loops
and blocks now run waiting handlers, as the interpreter does.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v2.6.2).
