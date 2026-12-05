# d6 2.0.0

d6 2.0 makes the changes that 1.x promised not to make: each one changes what a working program
does without raising an error. They were announced in 1.9, and since 1.9.1 d6 warns about every
use it can detect, so the way to upgrade is:

1. On 1.9.1 or later, run your tests with `DIAMOND_DEPRECATIONS=error`. Each remaining use stops
   the run with its file and line and the spelling to write instead.
2. Change those uses. The spellings it suggests mean the same in 1.x and 2.0, so you can make
   the changes before you upgrade, and keep running on 1.x until you're ready.
3. Upgrade to 2.0.

The sections below describe each change, what it breaks and what 1.9.1 does and doesn't warn
about.

## `HMAC.verify(key, data, signature)`

The positional arguments are in the same order as `HMAC.sha256(key, data)`. 1.x took
`(data, key, signature)`. A call in the old order doesn't raise; it returns `false`, so a signature
check fails closed.

```ruby
signature = HMAC.sha256("secret", "payload")
HMAC.verify("secret", "payload", signature)                         # => true
HMAC.verify(key: "secret", data: "payload", signature: signature)   # => true in 1.9 and 2.0
```

1.9.1 warns about every positional call.

## `File.delete` and `Dir.delete_tree` return the path

Every File and Dir call that changes the file system now returns the path it was given.
`File.delete` and `Dir.delete_tree` used to return `true`, or `false` when nothing was at the
path; they now return the path, or `nil`.

A truth test means the same as before, so `if File.delete(path)` and
`deleted += 1 if File.delete(path)` need no change. Code that compares the result with `true`
or `false` changes, and so does a method called on it, or a function declared `-> Bool` that
returns it. To keep a Bool in code that runs on both versions, write
`if File.delete(path) then true else false end`.

1.9.1 warns when the result is compared with `true` or `false`, or has a method called on it.
It can't see a result that is stored first, or returned from a function.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v2.0.0).
