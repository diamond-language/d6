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

## `chr` takes a code point

`chr(code)` and `code.chr()` build the character with that code point, the inverse of
`String#ord`, so `"é".ord().chr() == "é"`. A code from 128 up gives a character of two to
four bytes. In 1.x they built a single byte from 0 to 255.

```ruby
233.chr()                          # => "é"
233.chr().bytesize()               # => 2
[233].pack("C").bytesize()         # => 1, in 1.x and 2.0
[233].pack("U") == 233.chr()       # => true, in 1.x and 2.0
```

Codes below 128 give the same one-byte String as before. Code that builds binary data with
`chr`, such as a protocol header or a file signature, needs `pack("C")` or `pack("C*")`. A code
above 1114111 or a surrogate (55296 to 57343) raises `RangeError`; in 1.x anything above 255
did.

1.9.1 warns about each call with a code from 128 up, once per call site, as the program runs.
Code that never runs during your tests isn't reported.

## `x.class()` returns the class

`x.class()` returns the class itself, a value like `Author` or `Int`, instead of its name as a
String. A class prints as its name, so interpolation and `puts` read the same as before.

```ruby
5.class() == Int              # => true
5.class() == "Int"            # => false
5.class().to_s()              # => "Int"
```

What changes is code that treats the result as a String: a String method called on it
(`x.class().downcase()`), a comparison with a String, a Hash keyed by it and looked up by
name, or a value stored for JSON, which can't encode a class. Through 1.x a class equalled its
own name, so `x.class() == Author` reads the same in both. Write `x.class().to_s()` where you
need the name; it gives the String in every version.

`f.class()` for a function value is `Callable`, which is now also usable as a value, like
`Int`.

1.9.1 warns about a method other than `to_s` called on `x.class()`, and about comparing it
with a String literal. It can't see a result that is stored first.

## `Hash#select` with a one-parameter block returns a Hash

`select` and `filter` return a `Hash` whatever the block takes, as `reject` always has. A
one-parameter block gets the value, and its entry is kept when the block is true. In 1.x such
a block returned an Array of the chosen values.

```ruby
scores = {"ada" => 3, "bob" => 0}
scores.select() do |score| score > 0 end            # => {"ada": 3}
scores.values().select() do |score| score > 0 end   # => [3], in 1.x and 2.0
```

1.9.1 warns about each call with a block that doesn't take `|key, value|`, once per call
site, as the program runs.

## Also in 2.0.0

- **The REPL shows fields.** In the terminal and in the browser, an object prints with its
  fields, as `inspect` does (`#<Point x=1, y=2>`), instead of only `#<Point>`. A class value
  shows its name, and `p(1..10)` prints `1..10`.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v2.0.0).
