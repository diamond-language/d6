# Collections and Enumerable

[Language reference](syntax.md) · Previous: [Gradual typing and exceptions](types-and-errors.md) · Next: [Runtime features and debugging](runtime-reference.md)

- [Array and Hash literals](#array-and-hash-literals)
- [Building Arrays and Hashes](#building-arrays-and-hashes)
- [Array basics](#array-basics)
- [Equality and hashing](#equality-and-hashing)
- [Enumerable methods](#enumerable-methods)
- [Strings](#strings)
- [Formatting with `format`](#formatting-with-format)
- [Binary data with `pack` and `unpack`](#binary-data-with-pack-and-unpack)
- [Regular expressions](#regular-expressions)
- [Extending collections](#extending-collections)
- [More Array and Hash methods](#more-array-and-hash-methods)
- [Numbers and math](#numbers-and-math)
- [Tensor](#tensor)
- [Monotonic time](#monotonic-time)
- [Passwords, hashes and encryption](#passwords-hashes-and-encryption)
- [Compression and Base64](#compression-and-base64)
- [Version strings](#version-strings)
- [StringBuilder](#stringbuilder)
- [Prelude methods](#prelude-methods)

## Array and Hash literals

`[1, 2]` is an Array and `{"key": value}` is a Hash. Both take optional type
parameters.

A literal can span lines. A newline is allowed right after the opening bracket,
after each `,`, and before the closing bracket. The same rule holds for every
bracketed, comma-separated list: call arguments, `def` parameters, generic type
arguments, and so on.

```ruby
config = {
  "name": "myapp",
  "values": [
    1,
    2,
  ],
}
```

An array literal can splat one Array into place: `[head, *rest]`,
`[*items, last]`, or `[first, *middle, last]` build a new Array. A non-Array
operand raises `TypeError`. A literal takes only one splat; join more with
`concat`.

Array and hash literals hold up to 512 entries, within the enclosing function's
register and bytecode limits. A splat counts as one entry and can expand to more
than 512 values.

A hash literal also accepts Ruby's rocket separator: `{"a" => 1, 3 => "three"}`
means the same as `{"a": 1}`, and one literal can mix the two. The key is an
expression either way:

- `{a => 1}` uses the value of `a`.
- A bare `name: value` is not a symbol-key shorthand.

## Building Arrays and Hashes

`Array.new(n)` builds an Array of `n` nils, and `Array.new(n, fill)` one of `n`
copies of `fill` (`Array.new(3, 0)` is `[0, 0, 0]`).

- As in Ruby, every slot holds the same `fill` object, not a copy:
  `Array.new(2, [])` is two references to one inner Array.
- `n` must be an `Int` (`TypeError`, or a compile error for a literal of another
  type) and not negative (`ArgumentError`).
- `Array.new(n) do |i| ... end` fills each slot with the block's value for that
  index: `Array.new(3) do |i| i * i end` is `[0, 1, 4]`.

`Hash.new()` is an empty Hash. `Hash.new(default)` makes one whose missing keys
read as `default` instead of `nil`, so `counts = Hash.new(0)` then
`counts[word] += 1` counts words. `hash.default()` returns the default.

- Reading a missing key does not store it.
- Every missing key answers the same `default` object, so `Hash.new([])` shares
  one Array, as in Ruby.
- The default is fixed when the Hash is made.
- `dup`, `merge` and copies into another thread keep the default. Other methods
  that build a new Hash (`select`, `transform_values`, ...) do not.

## Array basics

`.push`, `.pop`, and `.length()` are native on both Array and Hash.

`array.join(separator = "")` converts each element to text and puts `separator`
between them, not after the last. It uses the same formatting as string
interpolation, including a user-defined `to_s`. It is native and O(n) overall.

`.slice(start, length)` works like `String#slice`. `start` is in `0..count`,
`length >= 0`, and the result is clamped to what is available instead of
raising past the end.

`array[a..b]` and `array[a...b]` take a Range. A negative bound counts from the
end: `array[1..-1]` is everything but the first element, and `array[0...-1]`
everything but the last. A start before the beginning or past the end raises
`IndexError`.

```ruby
tags = ["d6", "web", "cli", "db", "jit"]
tags.join(", ")      # => "d6, web, cli, db, jit"
tags.slice(1, 2)     # => ["web", "cli"]
tags.slice(3, 10)    # => ["db", "jit"]
tags[1..-1]          # => ["web", "cli", "db", "jit"]
tags[0...-1]         # => ["d6", "web", "cli", "db"]
tags.each_slice(2)   # => [["d6", "web"], ["cli", "db"], ["jit"]]
```

## Equality and hashing

`==` on Arrays and Hashes compares structure, not identity.

- **Array**: equal length and equal elements in order.
- **Hash**: equal entry counts, and every key present in both with an equal
  value, in any order. `{"a": 1, "b": 2} == {"b": 2, "a": 1}` is `true`.

Comparison recurses to a depth of 256 (`DIAMOND_STRUCTURAL_MAX_DEPTH`). That
bounds self-referential values such as `a = []; a.push(a)`: two different cyclic
values compare unequal instead of hanging. A cyclic value compared with itself
is `true` through an identity check before any recursion.

Hashing matches `==`. An Array or Hash used as a Hash key is hashed by its
contents (Array in order, Hash in any order), so `h[[1, 2, 3]]` finds a value
stored under a different `[1, 2, 3]` object.

An `Instance` compares by identity unless its class defines `==` (see
[Classes and modules](classes-and-modules.md)).

## Enumerable methods

Arrays have these Enumerable-style methods:

- **Shared with Hash** (driven by `.each`): `.each`, `.select`, `.map`,
  `.reduce`, `.count`, `.any?`, `.all?`.
- **Ordering and searching**: `.sort`, `.sort_by`, `.min`, `.max`, `.min_by`,
  `.max_by`, `.reject`, `.find`, `.each_with_index`, `.sum`.
- **Slicing and grouping**: `.take(n)`, `.drop(n)`, `.flat_map`, `.partition`,
  `.group_by`, `.zip(other)`, `.each_slice(n)`, `.each_cons(n)`, `.tally`,
  `.take_while`, `.drop_while`.

Details:

- `any?`, `all?`, `none?` and `one?` without a block test the elements
  themselves; only `nil` and `false` fail.
- `min(n)` and `max(n)` return the `n` smallest or largest as an `Array`.
- `sum(start)` adds onto `start` instead of `0` (`sum(0.0)`, `sum("")`), with or
  without a block.
- `sort` and `sort_by` are stable merge sorts, O(n log n). `sort_by` calls its
  block once per element. A blockless `sort` of all Ints or all Strings runs
  natively.
- `sort() do |a, b| ... end` orders by a block that returns a negative, zero or
  positive Int.
- When sorting or taking a min or max, Arrays compare element by element, then
  by length. So `words.sort_by() do |w| [w.length(), w] end` orders by length,
  then alphabetically.
- `.each_slice` and `.each_cons` collect every slice or window into an
  `Array[Array]` up front. With a block, each one is also passed to it.
- `.partition` returns `[matching, non_matching]`.
- `.group_by` returns a `Hash` keyed on the block's result.
- `.tally` returns a `Hash` of element to count.
- `.zip` pads the shorter array with `nil` out to the receiver's length, as Ruby
  does: `[1, 2, 3].zip([4, 5])` is `[[1, 4], [2, 5], [3, nil]]`.

A sales summary from a list of orders, using several of them together:

```ruby
orders = [
  {"customer": "ada", "status": "paid", "total": 40},
  {"customer": "bob", "status": "refunded", "total": 15},
  {"customer": "ada", "status": "paid", "total": 25},
  {"customer": "cy", "status": "paid", "total": 90}
]
paid, refunded = orders.partition() do |order| order["status"] == "paid" end
revenue = paid.sum() do |order| order["total"] end
revenue   # => 155

by_customer = paid.group_by() do |order| order["customer"] end
spend = by_customer.map() do |customer, list|
  [customer, list.sum() do |order| order["total"] end]
end
spend                                    # => [["ada", 65], ["cy", 90]]
top = spend.max_by() do |pair| pair[1] end
top                                      # => ["cy", 90]
statuses = orders.map() do |order| order["status"] end
statuses.tally()                         # => {"paid": 3, "refunded": 1}
```

The Hash versions are listed under [Prelude methods](#prelude-methods).

### Lazy pipelines

`.lazy()` on an Array, Range, or other Enumerable returns a `LazyEnumerator`.

- `map`, `select`, and `reject` compose and wait until a terminal method runs.
  Chained transforms build no intermediate Arrays.
- `each`, `to_a`, and `force` drain the pipeline.
- `take`, `find`, `any?`, and `all?` stop early. Arrays, Hash values, and Ranges
  stop producing values as soon as the terminal has its answer.
- Other methods behave as they do eagerly.

### Callbacks instead of blocks

`.each(callback)` and the Enumerable methods built on it (`.select`, `.count`,
`.any?`, `.all?`, `.reduce`, `.map`) also take a function value. On a Hash they
work over the values and ignore the keys.

```ruby
[1, 2, 3, 4].select(is_even)
{"a": 1, "b": 2}.count(is_positive)
[1, 2, 3].reduce(0, add)
```

### Enumerable in your own classes

Give a class an `each(callback)` method that calls `callback` once per item,
add `include Enumerable`, and its objects take the same blocks an Array does:

```ruby
class Playlist
  include Enumerable

  def initialize(songs: Array)
    @songs = songs
  end

  # Hands each song to the callback, which is all Enumerable needs.
  def each(callback)
    @songs.each() do |song| callback(song) end
  end
end

playlist = Playlist.new([
  {"title": "Intro", "seconds": 95},
  {"title": "Long Road", "seconds": 412},
  {"title": "Encore", "seconds": 230}
])

titles = playlist.map() do |song| song["title"] end
titles                                   # => ["Intro", "Long Road", "Encore"]
long = playlist.select() do |song| song["seconds"] > 200 end
long.length()                            # => 2
longest = playlist.max_by() do |song| song["seconds"] end
longest["title"]                         # => "Long Road"
```

The methods it gets fall into two groups, by how they read your `each`:

- **Read the items as `each` hands them over:** `map`, `select`, `count`,
  `any?`, `all?`, `reduce`, `each_until`, and `lazy`. These are the ones that
  also take a function value in place of a block (see above).
- **Copy every item into an Array, then use Array's version:** `to_a`, `sort`,
  `sort_by`, `min`, `max`, `min_by`, `max_by`, `reject`, `find`,
  `each_with_index`, `sum`, `take`, `drop`, `flat_map`, `partition`,
  `group_by`, `zip`, `each_slice`, `each_cons`, and `tally`. Each runs your
  `each` to the end first, so `find` and `take` read the whole collection even
  when the answer is near the front. For a large or endless source, start
  with `lazy()`, whose `take` and `find` stop early.

Enumerable's `sum` takes no block. It adds the items themselves, so it suits a
class whose `each` hands over numbers. An empty collection sums to `0`, and
Int and Float items mixed give a Float. Array's and Hash's own `sum` take a
block that picks the number from each item.

## Strings

d6 Strings are immutable. They hold bytes but count UTF-8 characters:
`"日本".length()` is 2. A byte that isn't valid UTF-8 counts as one character.
Lengths, indexes, slices, `reverse`, padding and `split("")` all work in
characters.

For binary data and wire protocols, use the byte methods: `bytesize`,
`byteslice(start, length)`, `getbyte(i)`, `bytes`, and `each_byte`.

### Common methods

- `.length()`, and `.empty?()` for zero length (like Array's and Hash's).
- `.index_of(needle)` returns a position or `nil`.
- `.slice(start, length)`.
- `.downcase()`, `.upcase()` and `.capitalize()` change ASCII case only.
  `capitalize` makes the first letter upper case and the rest lower case.
- `.reverse()` reverses by code point, not by grapheme cluster.
- `.strip()` trims ASCII whitespace from both ends; `.lstrip()` and `.rstrip()`
  trim one side.
- `.chomp()` removes one trailing `"\n"`, `"\r\n"` or `"\r"`. `.chomp(suffix)`
  removes `suffix` when the string ends with it. `.chomp("")` removes every
  trailing `"\n"` and `"\r\n"`.
- `.chars()` returns an `Array` of one-character Strings.
- `.repeat(n)` (or `s * n`) repeats the string `n` times. `n == 0` gives `""`,
  and a negative `n` raises `RangeError`.

Cleaning up a line of user input:

```ruby
line = "  Ada Lovelace  \n"
line.chomp().strip()                        # => "Ada Lovelace"
line.strip().downcase().split(" ")          # => ["ada", "lovelace"]
```

### Converting to numbers

`.to_i()` and `.to_f()` parse decimals leniently.

- `.to_f()` also accepts exponents, such as `"1e3"`.
- `.to_f()` overflows to `Infinity`; `.to_i()` raises.
- Neither skips leading whitespace.
- `"nan"` and `"inf"` parse as `0.0`, matching Ruby's `String#to_f`.

Strip input before converting it, since leading whitespace gives `0`:

```ruby
" 42".to_i()                       # => 0
" 42".strip().to_i()               # => 42
"PORT=8080".split("=")[1].to_i()   # => 8080
"12.5kg".to_f()                    # => 12.5
```

`.ord()` returns the first character's code point as an `Int`. An empty String
raises `IndexError`.

`Int#chr()` returns the character with that code point, so it reverses `ord`. A
code that isn't a Unicode code point raises `RangeError`; `[code].pack("C")`
builds a single byte. It is also the global `chr(code)`, which
a local or top-level function of the same name can shadow, like `gets()`.

### Indexing

- `s[i]` returns a one-character String. An index outside the string raises
  `IndexError`, and a negative index counts from the end (`s[-1]` is the last
  character).
- `s[start, length]` is `s.slice(start, length)`.
- `s[a..b]` and `s[a...b]` take a Range. A negative bound counts from the end,
  so `s[1..-1]` drops the first character. A start outside the string raises
  `IndexError`.
- `s[i] = x` raises `TypeError`, since Strings are immutable.

### Splitting

`.split(separator)` returns every piece around non-overlapping occurrences of
`separator`. An empty separator splits into one-character Strings.

Unlike Ruby, it keeps every piece, including empty ones from leading, trailing
or consecutive separators. This is a deliberate simplification.

`separator` can also be a `Regexp` (see
[Runtime features](runtime-reference.md)). The pieces are the text between
matches, plus what follows the last match, or the whole string when nothing
matches. A zero-width match is skipped, as in `.scan`. Any other separator type
raises `TypeError`.

```ruby
"a,,b,".split(",")                 # => ["a", "", "b", ""]
"a, b;c".split(/[,;] ?/)           # => ["a", "b", "c"]
date = "2026-11-30".split("-").map() do |part| part.to_i() end
date                               # => [2026, 11, 30]
```

### Prefixes, padding and translation

- `.start_with?(prefix, ...)` and `.end_with?(suffix, ...)` check literal
  Strings, not Regexps. Given several candidates, they are true when any one
  matches.
- `.ljust(width, padding)` and `.rjust(width, padding)` pad on the right or
  left with `padding`, repeated and cut as needed, up to `width`. A string
  already that long comes back unchanged. A negative `width` or an empty
  `padding` raises `ArgumentError`.
- `.tr(from, to)` translates characters, as in Ruby. `from` and `to` take
  `a-z`-style ranges, a leading `^` negates `from`, and `\` escapes a literal `-`
  or `^`. Each character found in `from` becomes the character at the same
  position in `to`. A shorter `to` repeats its last character, as in Ruby. An
  empty `to` deletes the matched characters. An empty `from` raises
  `ArgumentError`.

A non-String argument to any of these raises `TypeError`.

```ruby
"hello".start_with?("he")          # => true
"main.d6".end_with?(".rb", ".d6")  # => true
"abc".ljust(6, "-")                # => "abc---"
"abc".rjust(6, "-")                # => "---abc"
"hello".tr("el", "ip")             # => "hippo"
"hello".tr("aeiou", "*")           # => "h*ll*"
```

## Formatting with `format`

`.format(values)` is a `sprintf`-style formatter. `values` is one value or an
`Array` of them. `format % values` is the same, spelled as in Ruby:

```ruby
"Name: %s, Age: %d".format(["Alice", 30])  # => "Name: Alice, Age: 30"
"%05d".format(42)                          # => "00042"
"%-10s|".format("hi")                      # => "hi        |"
"%.2f" % 3.14159                           # => "3.14"
"%s=%d" % ["hits", 3]                      # => "hits=3"
```

| Directive | Argument | Output |
|---|---|---|
| `%d`, `%i` | `Int` or `Float` (truncated) | decimal |
| `%f` | `Float` or `Int` | 6 decimal places; `%.Nf` for `N` |
| `%x`, `%X`, `%o`, `%b` | `Int` | hex, octal, binary |
| `%s` | any value | the interpolation text, including a user-defined `to_s` |
| `%%` | none | a literal `%` |

- In a width, `-` left-justifies and `0` zero-pads (`%-10s`, `%05d`). `.N` sets
  `%f`'s precision.
- Each argument's type is checked against its directive (`TypeError` on a
  mismatch).
- Too few arguments raise `ArgumentError`; extra arguments are ignored.

Your format string is never passed to C's `printf`. d6 builds a conversion for
each directive from the parsed flags and hands `snprintf` one value of the right
type, so a format string cannot read the wrong argument.

## Binary data with `pack` and `unpack`

`Array#pack(template)` and `String#unpack(template)` / `unpack1` convert between
values and binary Strings.

| Directive | Meaning |
|---|---|
| `C c S s I i L l Q q J j` | integers (1, 2, 4, 4, 8 and 8 bytes), little endian |
| `n N` | integers, big endian |
| `v V` | integers, little endian |
| `e E` | single and double floats, little endian |
| `g G` | single and double floats, big endian |
| `f F d D` | single and double floats, native order (little endian on every d6 target) |
| `a A Z` | strings |
| `H` | hex |
| `U` | UTF-8 code points |
| `x` | a null byte |

A directive takes a count, or `*` for all that remain: `[1, 513].pack("CS")`,
`data.unpack("N*")`, `"\xde\xad".unpack("H*")`.

- `unpack` returns `nil` for an integer past the end of the data.
- After `s S i I l L q Q j J`, `>` makes the integer big endian and `<` little endian
  (`[258].pack("S>")`). `_` or `!` uses the C type's native size, which only changes
  `l` and `L`: 8 bytes, a 64-bit `long`. Elsewhere a modifier raises `ArgumentError`.
- A float directive takes a `Float` or an `Int`; a single (`e`, `g`, `f`) is rounded to
  32 bits. `unpack` returns `nil` for a float past the end of the data, as for an integer.
- An unknown directive raises `ArgumentError`.

## Regular expressions

### Regexp literals

`/pattern/` is the same as `Regexp.new("pattern")`. Flags go after the closing
slash: `i` (ignore case), `m` (`.` matches newline) and `x` (extended). For
example `"a1 b22".scan(/[0-9]+/)`, `/hello/i.match?(text)`, or `when /^cost/`.

A slash starts a regex only where an expression can start. After a value (a
name, number, string, `)`, `]`, `}` or `end`) it is division:

- `x /2/ 3` stays arithmetic.
- `puts /x/` needs parentheses: `puts(/x/)`.

Write `\/` for a slash inside the pattern. Literals do not interpolate: `#{}`
is a compile error, so build the pattern with `Regexp.new`. A literal compiles
each time it is evaluated, so move one out of a hot loop.

### `sub`, `gsub` and `scan`

`.sub(pattern, replacement)` replaces the first match of `pattern`, and
`.gsub(pattern, replacement)` every match. `pattern` is a `Regexp`, or a String
matched literally, as in Ruby: `"a.b".gsub(".", "-")` is `"a-b"`.

The replacement can hold Ruby-style backreferences:

- `\0` is the whole match, and `\1`, `\2`, ... are capture groups.
- `\&` is the whole match, and `\\` a literal backslash.
- Any other backslash stays as written: `"a".sub("a", "x\\y")` gives `x\y`.

Given a block instead of a replacement, they pass each matched String to the
block and substitute its result, converted with `to_s`.
`"a1 b22".gsub(Regexp.new("[0-9]+")) do |n| n.to_i() * 2 end` gives
`"a2 b44"`.

`.scan(pattern)` takes a `Regexp` or a literal String and returns an `Array` of
every match. Each element is the matched String when `pattern` has no capture
groups, or an `Array` of that match's captures when it does.

```ruby
"hello world".gsub(Regexp.new("o"), "0")                  # => "hell0 w0rld"
"2024-01-15".gsub(Regexp.new("(\\d+)-(\\d+)-(\\d+)"), "\\3/\\2/\\1")  # => "15/01/2024"
"a1 b22 c333".scan(Regexp.new("[0-9]+"))                   # => ["1", "22", "333"]
"key1=val1;key2=val2".scan(Regexp.new("([a-z0-9]+)=([a-z0-9]+)"))
# => [["key1", "val1"], ["key2", "val2"]]
```

See the [Regexp guide](runtime-reference.md#regexp) for pattern and option
syntax.

## Extending collections

You can add methods to the built-in collections in d6 source:

- `def array_name(values, ...)` adds `.name(...)` to Arrays.
- `def hash_name(values, ...)` adds it to Hashes.
- `def enumerable_name(values, ...)` is the shared fallback for both.

A trailing `?` is left out of the function name, so
`array_large(values, minimum)` implements `values.large?(minimum)`. A built-in
VM operation of the same name wins over an extension.

[Prelude methods](#prelude-methods) lists the other prefixes (`string_`,
`integer_`, ...).

## More Array and Hash methods

### Array

- `values.first()` and `values.last()` return the first or last element. On an
  empty array, `[]`'s `IndexError` propagates.
- `values.first_or(fallback)` and `values.last_or(fallback)` return `fallback`
  when the array is empty.
- `values.empty?()` is true for zero elements.
- `values.include?(needle)` is true when any element `==` `needle`.
- `values.index_of(needle)` returns the first such position, or `nil`.
- `values.reverse()` returns a new array in reverse order.
- `values.concat(other)` (or `values + other`) returns a new array with
  `other`'s elements appended.
- `values.compact()` returns a new array without `nil` elements.
- `values.uniq()` keeps the first occurrence of each distinct (`==`) element, in
  order. `uniq() do |x| key end` compares by the block's key.
- `values.flatten()` flattens nested arrays all the way down, as Ruby does.
  `values.flatten(depth)` flattens only that many levels.
- `values.delete_at(index)` removes and returns the element at `index`, in
  place, like `.push` and `.pop`. Out of bounds, it returns `nil` and changes
  nothing.
- `array_sort(values: Array[Int])` returns a new sorted array and leaves the
  input alone. It accepts only Ints and checks first, reporting
  `expected Array[Int], got Array` for any other element.

### Hash

- `hash.delete(key)` removes `key` and returns its value, or `nil` when `key`
  is absent. The other entries keep their order, and a deleted key added again
  goes to the end. It is native and O(n), since later entries move down. Its
  static type is the value type or `Nil`. A frozen Hash raises `FrozenError`.
- `hash.clear()` removes every pair and returns the same, now empty, Hash, in
  one O(n) pass. It only drops the Hash's references, not the values. A frozen
  Hash raises `FrozenError`, and extra arguments raise `ArgumentError`.
- `hash.fetch(key, fallback)` returns the value at `key`, or `fallback` when the
  key is absent.
- `hash.keys()` and `hash.values()` return Arrays, in insertion order.
- `hash.include_key?(needle)` is true when `needle` is a key.
- `hash.map_values(callback)` returns a new Hash with the same keys and each
  value passed through `callback`.
- `hash.empty?()` is true for zero pairs.
- `hash.merge(other)` returns a new Hash: the receiver's pairs, then `other`'s on
  top, so `other` wins a conflict. With a block,
  `a.merge(b) do |key, old, new| old + new end` stores what the block returns.

Many of these are prelude functions underneath (`array_reverse`,
`array_concat`, ...). Call them with receiver syntax.

## Numbers and math

`Int` and `Float` are plain values, not heap objects, but they have a few
methods. `.second(s)()` through `.week(s)()` return seconds, which combine with
`.ago()` and `.from_now()` to give wall-clock `Time` values. See the
[Time guide](time.md).

These numeric helpers are plain functions. Each takes `Int | Float`, and mixed
arguments promote as in arithmetic:

- `abs(x)` follows negation's overflow rule. `abs` of the most negative 64-bit
  `Int` becomes an arbitrary-precision `Int` instead of raising or wrapping.
- `min(a, b)` and `max(a, b)`.
- `mod(a, b)` is the C-style remainder that goes with truncating division. Its
  result keeps the dividend's sign, unlike `%`, which floors: `mod(-7, 3)` is
  `-1`, not `2`, and `mod(-7.0, 3.0)` is `-1.0`.
  - `b == 0` raises `ZeroDivisionError`, as integer division does.
  - `b == 0.0` raises `RangeError`. Float division by zero does not raise, but
    truncating its `Infinity` or `NaN` result does.

`sqrt(x)`, `sin(x)`, `cos(x)`, `tan(x)`, `exp(x)`, `log(x)` and `tanh(x)` take
`Int | Float` and return a `Float`. Results follow IEEE-754 with no extra checks, so
`sqrt(-1.0)` is `NaN`, not an error.

`pow(base, exponent)` is `base ** exponent`: an exact `Int` for an `Int` base and a
non-negative `Int` exponent (`pow(2, 10)` is `1024`), and a `Float` otherwise.

## Tensor

`Tensor` is a dense, row-major matrix of Floats.

**Construction:**

- `Tensor.zeros(rows, cols)`.
- `Tensor.from_array(nested_array)`, from an `Array` of same-length Arrays of
  Ints or Floats.
- `Tensor.random(rows, cols, seed)` fills deterministic values in `[-1, 1)` in
  C. That is much faster than building large weight matrices through
  `from_array` and a d6 loop.

**Access and shape:**

- `#rows()`, `#cols()`.
- `#get(row, col)` and `#set(row, col, value)`. Out of bounds raises
  `IndexError`, as `Array#[]` does.
- `#transpose()` returns a fresh copy, and `#to_a()` a nested Array.
- `#column_sums()`, `#columns(start, count)`, `#add_columns!(start, other)`,
  `#clone()`.

**Arithmetic:**

- `#matmul(other)` is threaded and blocked. Mismatched shapes raise `TypeError`.
- In-place mutators return the receiver: `#add!(other)`, `#scale!(scalar)`,
  `#add_bias!(bias)`, `#row_softmax!()`, `#gelu!()`.

**Backward passes:**

- `#softmax_backward(grad_output)` and `#gelu_backward(grad_output)`, called on
  the original input.
- `#layernorm_forward(gamma, beta, eps)` returns `[output, normalized, inv_std]`
  as an `Array[Tensor]`.
- `#layernorm_backward(gamma, grad_output, inv_std)`, called on
  `layernorm_forward`'s `normalized` result, returns
  `[grad_x, grad_gamma, grad_beta]`.

The in-place and backward methods exist because a training loop
(`examples/transformer`) spent its time in per-element `#get` and `#set` calls.
`examples/transformer/lib/tensor_ops.d6` wraps them in friendlier d6, and that
example's `gradcheck.d6` checks every formula against finite-difference
gradients.

`Tensor` is deliberately narrow. It has no broadcasting, only 2D shapes, and no
built-in autodiff. The example's reverse-mode autograd (`lib/var.d6`,
`autograd.d6`) is ordinary d6 on top of these primitives. See the "Scope" section
of `examples/transformer/README.md` for what a real training workload still
needs.

## Monotonic time

`Time.monotonic()` returns seconds from `CLOCK_MONOTONIC` as a `Float`. Only the
difference between two readings means anything: it is not a calendar time and
not comparable across processes. Use it for timing, such as
`elapsed = Time.monotonic() - start` in a rack middleware.

For wall-clock and calendar `Time` values, see the [Time guide](time.md).

## Passwords, hashes and encryption

### BCrypt

`BCrypt.hash(password: String, cost: Int)` and
`BCrypt.verify(password: String, digest: String) -> Bool` hash passwords with
real `$2b$` bcrypt from the system's `libxcrypt`.

- `.hash` always takes both arguments. The default cost of 12 lives in
  `packages/active_record` (`#secure_password=`), not here.
- A `cost` outside `4..31` raises `ArgumentError` before any hashing.
- `.verify` re-derives the digest using `digest` as the salt and settings, and
  compares in constant time.
- A malformed or non-bcrypt `digest` makes `.verify` return `false`, not raise.
  Checking a password against a bad hash is a normal outcome.
- A password with a NUL byte in it raises `ArgumentError` from `.hash` and never
  matches in `.verify`. bcrypt itself reads only the first 72 bytes of a password.

```ruby
digest = BCrypt.hash("hunter2", 12)   # => "$2b$12$..."
BCrypt.verify("hunter2", digest)      # => true
BCrypt.verify("wrong", digest)        # => false
```

BCrypt needs libxcrypt. Linux distributions on glibc ship it, and the static release
tarball has it built in. In a d6 built where `crypt()` has no bcrypt (Alpine, FreeBSD,
macOS), `BCrypt.hash` raises "BCrypt.hash is not
supported on this platform's crypt() implementation" and `BCrypt.verify` returns
`false`. See [Portability](portability.md).

### SecureRandom

- `SecureRandom.bytes(n: Int) -> String` returns `n` cryptographically random
  bytes from OpenSSL's `RAND_bytes`, as a raw String. d6 Strings are byte
  buffers, so there is no separate binary type.
- `SecureRandom.hex(n: Int) -> String` returns `n` random bytes hex-encoded, as
  `2*n` characters.

Both raise `ArgumentError` for a negative `n`, or one too large for OpenSSL's
`int`. Use them for session, remember-me and password-reset tokens:
`SecureRandom.hex(32)` is a 256-bit token in 64 hex characters.

### Digest and HMAC

`Digest.sha256(data: String) -> String` returns the lowercase hex SHA-256 of the
string's bytes. `HMAC.sha256(key: String, data: String) -> String` returns the
keyed HMAC, also 64 lowercase hex characters. Both keep embedded NUL bytes and
use OpenSSL's `libcrypto`.

```ruby
Digest.sha256("abc")
HMAC.sha256("secret", "payload")
```

`HMAC.verify(key, data, signature) -> Bool` recomputes
`HMAC.sha256(key, data)` and compares it with `signature` in constant time
(`CRYPTO_memcmp`, as `BCrypt.verify` uses). A plain `==` would leak timing. A
`signature` of the wrong length or not in hex returns `false`, not an exception.

```ruby
signature = HMAC.sha256("secret", "payload")
HMAC.verify("secret", "payload", signature)                          # => true
HMAC.verify(key: "secret", data: "payload", signature: "forged")    # => false
```

The arguments are in `HMAC.sha256`'s order, or named. Before 2.0 the positional
order was `(data, key, signature)`, and a swapped call returns `false` rather
than raising.

`Digest.sha1(data)` and `HMAC.sha1(key, data)` are the same pair with SHA-1, 40
lowercase hex characters. SHA-1 is weak for new signing. It is here because TOTP
(RFC 6238) requires HMAC-SHA1. `HMAC.verify` has no SHA-1 form; it only checks
`HMAC.sha256`.

### Cipher

`Cipher.encrypt(key: String, plaintext: String) -> String` and
`Cipher.decrypt(key: String, blob: String) -> String | Nil` are AES-256-GCM
authenticated encryption, through OpenSSL's `EVP_CIPHER` API.

- `key` must be exactly 32 raw bytes (`SecureRandom.bytes(32)`), or
  `ArgumentError`.
- `.encrypt` makes a fresh random 12-byte nonce on every call. It returns one
  binary String: the nonce, the 16-byte GCM tag, then the ciphertext.
  `.decrypt` needs only the key and that blob.
- `.decrypt` returns `nil` for a wrong key or a tampered or truncated blob. A
  forged or expired encrypted cookie is a normal event, as with
  `BCrypt.verify` and `HMAC.verify`.
- The GCM tag check gives both secrecy and tamper detection, so there is no
  separate signature step.

```ruby
key = SecureRandom.bytes(32)
blob = Cipher.encrypt(key, "sensitive session data")
Cipher.decrypt(key, blob)             # => "sensitive session data"
Cipher.decrypt(SecureRandom.bytes(32), blob)  # => nil (wrong key)
```

`packages/cookies` builds signed and encrypted cookie helpers on `HMAC.verify`
and `Cipher`.

## Compression and Base64

### Gzip

`Gzip.compress(data: String) -> String` and
`Gzip.decompress(data: String, max_size: Int) -> String` are gzip-wrapped
deflate, through zlib.

- `.decompress` also detects a plain zlib stream. Some servers send that for
  `Content-Encoding: deflate`, and this covers both forms.
- `max_size` bounds the decompressed output and is checked as it grows. Past the
  limit, `.decompress` raises `IOError` before building an oversized buffer,
  which protects against a "zip bomb" in a network response.
- Corrupt or truncated input raises `IOError`, not `nil`. Unlike
  `Cipher.decrypt`, bad input here is not an expected event.

```ruby
compressed = Gzip.compress("some text")
Gzip.decompress(compressed, 10 * 1024 * 1024)  # => "some text"
```

### Base64

`Base64.encode(data: String) -> String` and `Base64.decode(data: String) -> String`
use the standard RFC 4648 alphabet with padding, through OpenSSL. HTTP Basic auth
(`Authorization: Basic <base64>`) needs them.

`.decode` checks the characters itself instead of relying on OpenSSL, whose
leniency varies by version. Malformed input (a wrong length, an invalid
character, misplaced `=` padding) raises `ArgumentError` with a clear message.

```ruby
Base64.encode("hello world")              # => "aGVsbG8gd29ybGQ="
Base64.decode("aGVsbG8gd29ybGQ=")          # => "hello world"
```

## Version strings

`SemVer` compares and checks version strings with the same grammar and
precedence `facet` uses. A version may start with `v`, as a git tag often does.

- `SemVer.valid?(text: String) -> Bool`
- `SemVer.compare(a: String, b: String) -> Int` is -1, 0 or 1. Numeric prerelease
  identifiers compare as numbers, a prerelease sorts before its release, and build
  metadata is ignored.
- `SemVer.satisfies?(version: String, range: String) -> Bool` takes the ranges
  `Cutfile` does (`^1.2.0`, `~1.2.0`, `>=1.0.0 <2.0.0`). On 0.x a caret range
  doesn't cross a minor.

`compare` and `satisfies?` raise `ArgumentError` for a malformed version or range.

```ruby
["1.10.0", "1.2.0", "1.2.0-rc.1"].sort() do |a, b| SemVer.compare(a, b) end
# ["1.2.0-rc.1", "1.2.0", "1.10.0"]
SemVer.satisfies?("0.4.1", "^0.4.0") # true
```

## StringBuilder

`result = result + piece` in a loop is quadratic, because each step copies the
whole string so far. `StringBuilder`, from the prelude (`lib/core.d6`), avoids
that:

```ruby
sb = StringBuilder.new()
sb.append("hello")
sb.append(", world")
sb.to_s()        # => "hello, world"
"#{sb}"           # same, via to_s
sb.length()       # => 12
```

`#append` returns `self`, so calls chain: `sb.append("a").append("b")`.

It is a plain d6 class. `#append` pushes `"#{piece}"` onto an internal Array,
and `#to_s` calls `.join("")` once, so building a string costs O(n) overall.

## Prelude methods

Beyond the methods above, built-in values answer most of the everyday
Enumerable-style methods. They're ordinary d6 functions in the prelude
(`lib/core.d6`, named `diamond_array_…`, `diamond_hash_…`, and so on) that
the VM finds when a value has no native method of that name. A program can
define its own `array_foo(values, ...)` (or `hash_`, `string_`, `integer_`,
`float_`, `numeric_`) function to add a method, or to replace one of these.

- **Array**: `size`, `insert(i, x)`, `unshift(x)`, `shift`, `clear`,
  `replace(other)`, `delete(x)`, `delete_if`, `keep_if`, `fill(x)`,
  `first(n)`, `last(n)`, `count()` / `count(x)` / `count { }`,
  `find_index`/`index`/`rindex` (a value or a block), `values_at`, `dig`,
  `to_h`, `transpose`, `minmax`, `sum { }`, `filter_map`, `each_with_object`,
  `none?`, `one?` (both also blockless), `inject`, `product`, `combination(k)`,
  `chunk_while`, `slice_when`, `intersect?(other)`, `zip` with up to six arrays,
  `rotate`, `shuffle`, `sample`, `to_a`. Operators: `a + b`, `a - b` (elements
  not in `b`), `a & b`, `a | b`, `a * n`, `a * ", "` (join), and a negative
  index (`a[-1]`) or `a[start, length]`.
- **Hash**: a block that takes two parameters gets `(key, value)`, as in
  Ruby; a one-parameter block still gets the value, as Hash iteration always
  has. `map`, `select`/`filter` and `reject` (both a `Hash`), `any?`, `all?`, `none?`, `count`, `find`, `sum`, `min_by`, `max_by`,
  `sort_by`, `sort`, `group_by`, `partition`, `filter_map`,
  `each_with_object` (a three-parameter block gets `(key, value, memo)`),
  `each_with_index`, `first` / `first(n)` (`[key, value]` pairs),
  `values_at` / `fetch_values` (raising `IndexError` for a missing key), `to_a`,
  `size`, `key?`/`has_key?`/`include?`/`member?`, `value?`, `dig`,
  `transform_values`, `transform_keys`, `invert`, `update`, `slice`, `except`,
  `compact`, `delete_if`/`keep_if` (in place, like Array's), and `fetch(key)`
  without a fallback (an `IndexError` for a missing key). `any?`, `all?` and
  `none?` without a block ask about the entries.
- **String**: `size`, `bytesize`, `index`, `rindex`, `count(chars)`,
  `delete(chars)`, `squeeze` / `squeeze(chars)`, `index(needle, start)`,
  `swapcase`, `lines`, `each_line`, `each_char`, `each_byte`, `center`, `chop`,
  `partition`, `delete_prefix`, `delete_suffix`, `casecmp?`, `between?`,
  `match?(regexp)`, `to_sym`, `hex`, `oct`, `to_i(base)`, `getbyte(i)`,
  `split()` (on whitespace), `split(separator, limit)`, `insert(index, other)`
  and `prepend(other)` (new Strings, like every String method), and
  `ljust`/`rjust` with a default space pad.
- **Int and Float**: `**` (exact for an `Int` base and a non-negative `Int`
  exponent, a `Float` otherwise), `pow`, `clamp`, `between?`, `divmod`,
  `fdiv`, `zero?`, `positive?`, `negative?`, `even?`, `odd?`, `succ`,
  `pred`, `gcd`, `lcm`, `digits`, `to_s(base)`, and on Float `truncate`,
  `nan?`, `infinite?`, `finite?`, and `floor(digits)`/`ceil(digits)`/
  `round(digits)`; on Int, `step(limit, by) do |i| ... end` (downward for a
  negative `by`).
- **Every value**: `to_s()` (the text interpolation gives it) and `nil?()`;
  `Callable#arity` and `Callable#call(args...)`.
- **Math**: `Math.sqrt`, `cbrt`, `sin`, `cos`, `tan`, `exp`, `log`, `log2`,
  `log10`, `tanh`, `hypot`, `pi`, `e`. The same builtins are also plain
  functions (`sqrt(x)`).
- **Range**: `step(n)`, `first(n)`, `reverse_each`.

`values_at`, `fetch_values`, `dig`, `slice`, and `except` take up to six
arguments, and `zip` up to six arrays.
