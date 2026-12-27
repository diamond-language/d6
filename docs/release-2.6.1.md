# d6 2.6.1

2.6.1 is 2.6.0 with one bug fixed, in the JIT.

**If you run with `DIAMOND_JIT=1`, upgrade, or turn the JIT off until you can.** It is off unless
you set that variable, and nothing else changes.

## The fix

With the JIT on, a method called on the result of `text[0, 40]` could raise "undefined method
'strip' for String", although it had worked until then. It started once the code around the call
had run often enough to be compiled, so a server could run well for minutes and then fail every
request that reached that code. The JIT took a value whose class it didn't know for an object of
the program's first class.

Bytecode caches written by earlier versions are rebuilt the first time a program runs.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v2.6.1).
