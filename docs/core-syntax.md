# Core syntax and values

[Language reference](syntax.md) · Next: [Functions, closures, and calls](callables.md)

d6 is object-oriented, expression-oriented, and gradually typed, with
`end`-delimited blocks. Types are optional annotations on top of dynamic
dispatch, not a separate object model.

This page tours the surface syntax. For more, see:

- [Design and VM architecture](internal/design.md) for how programs compile and
  run
- [Object model](object-model.md), [Fibers](fibers.md), and
  [I/O and native services](io.md)
- [Cuts](packages.md) for packages such as `http`, a server and client built on
  the I/O primitives, installed with `facet`

Contents:

- [Running a program](#running-a-program)
- [Source files and imports](#source-files-and-imports)
- [Basics](#basics)
- [Strings](#strings)
- [Heredocs](#heredocs)
- [Case/when](#casewhen)
- [Ternary](#ternary)
- [Method chains across lines](#method-chains-across-lines)
- [Safe navigation](#safe-navigation)
- [Endless methods](#endless-methods)
- [Compound assignment](#compound-assignment)
- [Writer-call assignment sugar](#writer-call-assignment-sugar)
- [Multiple assignment](#multiple-assignment)
- [Numbers](#numbers)
- [Ranges](#ranges)
- [inspect](#inspect)
- [Symbols](#symbols)

## Running a program

`d6 program.d6` runs the file and prints only what it writes with `puts` and the
other output calls.

The REPL and `d6 -e CODE` also print the value of the last top-level expression,
so `d6 -e '20 + 22'` prints `42`. Set `DIAMOND_PRINT_RESULT` to `1` to make a
file run, or an executable from `d6 build`, print that value too; the test suite
runs its cases that way.

## Source files and imports

`.d6` is the source extension. `.di` files still work for backward
compatibility, but use `.d6` for new files. Compiled caches (`.d6c`) live in a per-user cache
directory, not beside the source ([caching](caching.md)).

An extensionless `require` tries `.d6` first and falls back to `.di` only when
the `.d6` file is missing. For example, with these three files in one directory:

```ruby
# helper.d6
def answer() = 42
```

```ruby
# helper.di
def answer() = 99
```

<!-- doc-check: skip -->
```ruby
# main.d6
require "helper"
answer()  # => 42: helper.d6 takes precedence over helper.di
```

An explicit `require "helper.di"` loads the legacy file, so `answer()` returns
`99`.

## Basics

```ruby
x = 0
sum = 0
while x < 10
  x = x + 1
  if x > 5
    sum = sum + x
  end
end
```

- `if`, `while`, `begin` and the rest are expressions; a block's last line is its
  value.
- Blocks end with `end`. There are no braces.
- `next` and `break` work inside loops.
- `#` comments to the end of the line. A line starting with `=begin`, at column 1 and
  followed by a space or the line end, opens a block comment that runs through the next
  line starting with `=end`; words after either marker are part of the comment. An
  unclosed `=begin` is a compile error.
- A function can have up to 128 named locals in scope, parameters included.
  Large generated functions also have register and bytecode limits.

### One-line loops

A one-line loop puts the condition after the statement: `i += 1 while i < 10`
and `i -= 1 until i == 0`.

- As in the block form, the condition is tested first, so the statement may never
  run. The loop evaluates to `nil`.
- The statement must be an assignment or an expression, not `return`, `break`,
  `next`, a declaration, or a block-form `if` or `while`.
- One modifier per statement.

### Loops that run their body first

`begin ... end while cond` (or `until`) runs the body once before testing the condition:

```ruby
attempts = 0
begin
  attempts += 1
end while attempts < 3
attempts   # => 3
```

- The modifier goes on the same line as the `end`.
- Locals the body assigns are in scope in the condition.
- `next` goes to the condition and `break` leaves the loop. The body may have `rescue`,
  `else` and `ensure` clauses; without the modifier, a `begin` still needs one.
- It is a statement, as in Ruby: in `x = begin ... end while cond` the modifier applies
  to the whole assignment, with the condition tested first.

### Assignment as an expression

An assignment in parentheses is an expression whose value is the assigned value.
It lets a loop read its next item in the condition:

<!-- doc-check: skip -->
```ruby
while (line = file.gets()) != nil
  puts(line)
end
```

The parentheses are required. `if x = value` is an error that asks for them,
since without them it is usually a mistyped `==`.

## Strings

Double-quoted strings take `#{expression}` interpolation and these escapes:

| Escape | Byte or text |
|---|---|
| `\n`, `\r`, `\t` | newline, carriage return, tab |
| `\0`, `\a`, `\b`, `\e`, `\f`, `\v` | NUL, bell, backspace, escape, form feed, vertical tab |
| `\s` | a space |
| `\"`, `\'`, `\\`, `\#` | the character itself |
| `\xH`, `\xHH` | one byte, from one or two hex digits |
| `\uHHHH`, `\u{H...}` | a Unicode code point, stored as UTF-8 |

For example: `"\x89PNG\r\n"`, `"caf\u00e9"`, `"\u{1F600}"`. Any other backslash
pair is a compile error, so a Windows path needs doubled backslashes:
`"C:\\temp"`.

Single-quoted strings keep their text as written. They don't interpolate, and
only two escapes apply: `\\` is one backslash and `\'` is a quote. Every other
backslash stays, as in Ruby:

```ruby
'C:\temp\#{x}'   # => "C:\\temp\\#{x}"
'it\'s'          # => "it's"
```

`require` and `require_cut` take either kind of quote. For String methods, see
[Collections](collections.md#strings).

## Heredocs

A heredoc is a String written as the lines below its opener. `<<~NAME` starts
one, and the body runs to the line holding `NAME` alone, indented or not.

- The indentation the body lines share is removed, ignoring blank lines, so the
  text can be indented with the code around it.
- Each line keeps its newline.
- Escapes and `#{}` work as in a `"..."` string, and quotes need no escaping.

```ruby
name = "Ada"
page = <<~HTML
  <p class="greeting">
    Hello, #{name}!
  </p>
HTML
page   # => "<p class=\"greeting\">\n  Hello, Ada!\n</p>\n"
```

`<<~'NAME'`, with quotes, is raw: backslashes and `#{` are kept as written.

```ruby
<<~'PATTERN'.strip()   # => "C:\\temp\\#{x}"
  C:\temp\#{x}
PATTERN
```

- The rest of the opener's line is ordinary code, so a heredoc can be an argument
  or a receiver: `puts(<<~TEXT.strip())`.
- A line that opens two heredocs takes their bodies in order.
- A space and a tab each count as one column, so mix them only if every line uses
  the same mix.
- There are no `<<-NAME` or bare `<<NAME` forms; `<<~` covers them.

## Case/when

```ruby
def classify(n)
  case n
  when 0
    "zero"
  when 1, 2, 3
    "small"
  else
    "big"
  end
end
classify(2)   # => "small"
```

`case SUBJECT` tries each `when` pattern against the subject in turn. Like `if`,
it is an expression: its value is the matched branch's last line, the `else`
branch, or `nil` when nothing matches and there is no `else`.

- A `when` can list several values (`when 1, 2, 3`). They are tried left to
  right, and later ones aren't evaluated after a match.
- `when VALUE then BODY` gives a one-line branch, like `if COND then BODY`.

### How patterns match

Matching follows Ruby's `===` rules:

- A `Range` tests whether the subject is inside it.
- A `Regexp` searches a String subject.
- A class name matches its instances and those of its subclasses. Built-in types work the
  same way: `when Int`, `when String`.
- Anything else uses equality with the pattern as receiver, so a class can
  customize matching with `def ==(value)`.

```ruby
def describe(value)
  case value
  when Int then "a number"
  when /^#/ then "a comment"
  when String then "text"
  else "something else"
  end
end
describe(5)          # => "a number"
describe("# note")   # => "a comment"
```

### Array patterns

Array patterns match a nested shape and bind lowercase names:

```ruby
case event
when ["score", [1..100, points], Player, _]
  record(points)
else
  reject(event)
end
```

- Each bracketed level must be an Array of exactly the written length, unless it
  has a rest binding.
- `[head, *tail]` captures the remaining elements. `[head, *middle, tail]` keeps
  the written suffix and captures everything between.
- A rest binding takes zero or more elements as a fresh Array. `*_` takes them
  and discards them. One rest binding per level.
- Nested entries match with the same literal, Range, Regexp, class, and equality
  rules.
- A lowercase bare name binds that element for the branch; `_` ignores it.
- `^name` compares against an existing local's value instead of rebinding it, as
  in `[^expected_kind, payload]`. Pins work at any depth. An undefined or
  non-lowercase pin is a compile error.
- Bindings are written only after the whole pattern matches, so a failed match
  never half-updates locals.
- A binding Array pattern must be the only pattern in its `when`.

### Hash patterns

Hash patterns require each written key and allow extra keys:

```ruby
case event
when {"kind": ^expected_kind, "payload": {"score": score}}
  record(score)
else
  reject(event)
end
```

- Keys are ordinary expressions with normal Hash key equality.
- Values take the same patterns as Array entries: literals, nested patterns,
  bindings, `_`, and `^local` pins.
- A missing key fails, even when the value pattern would match `nil`.
- `{}` matches any Hash.
- A trailing `**remaining` gets every unmatched entry in a fresh Hash. `**_`
  accepts them without building a Hash. It must come last, and works at any
  depth.

### Object patterns

Object patterns check the class and read values through public readers:

```ruby
case event
when ScoreEvent{player: Player{name: name}, points: ^expected_points}
  record(name)
else
  reject(event)
end
```

- The subject must be an instance of the class or a subclass.
- Each reader must exist on that class, take no arguments, and be public, or the
  pattern is a compile error.
- Reader results take nested object, Array, and Hash patterns, bindings, `_`, and
  `^local`.
- `Class{}` checks the class only.
- Bindings are written only after every reader matches.

### Guards

Any `when` pattern can have an `if` guard:

```ruby
case event
when {"score": score, **metadata} if score > minimum && metadata.length() > 0
  accept(score, metadata)
else
  reject(event)
end
```

The guard runs after the pattern matches and can use its bindings. A false guard
moves on to the next `when` without touching any locals. Bindings are written
just before the branch body runs.

### Alternatives

Comma-separated collection patterns can be alternatives when each binds exactly
the same names:

```ruby
case message
when ["score", value], {"score": value} if value > minimum
  accept(value)
else
  reject(message)
end
```

- Alternatives are tried left to right, and the first structural match wins.
- Binding order may differ, but a missing or extra name is a compile error.
- One guard covers the whole clause. A false guard doesn't retry later
  alternatives.

### Case without a subject

Leaving out the subject makes a boolean case:

```ruby
case
when score >= 90
  "excellent"
when score >= 70, override?
  "passing"
else
  "retry"
end
```

Each `when` expression is tested for truthiness, left to right, and `if` guards
still work. Array and Hash literals here are ordinary values, not patterns;
pattern bindings need a subject.

### Exhaustiveness checking

A `case` whose subject has a *closed* type must cover every member, with an
`else` or an unguarded `when` for each, or it is a compile error. A subject's
type is closed when it is:

- an explicit union of user classes and `nil` (`shape: Circle | Square`,
  `shape: Circle | Nil`), or
- a plain (non-union) type naming a
  [sealed class](classes-and-modules.md#sealed-classes). Every direct subclass
  must then be covered.

```ruby
def area(shape: Circle | Square)
  case shape
  when Circle
    3.14159 * shape.radius() * shape.radius()
  end
  # error: case is not exhaustive over its subject's known closed type;
  # missing: Square; add the missing branch or an 'else'
end
```

Adding `when Square ... end` or an `else` fixes it. The sealed-class form works
the same without writing the union:

```ruby
sealed class Shape
end
class Circle < Shape
  # ...
end
class Square < Shape
  # ...
end
def area(shape: Shape)   # plain type, not a union -- Shape being sealed
  case shape              # is what makes this exhaustible at all
  when Circle
    3.14159 * shape.radius() * shape.radius()
  when Square
    shape.side() * shape.side()
  end
end
```

The check only adds errors where an uncovered path would have returned `nil`. It
never changes what a covered `case` does. The error names every uncovered
member, including `Nil` and a sealed class's direct subclasses.

**Not checked:**

- A single non-union type naming a class that isn't sealed, such as `n: Int` or
  an ordinary `shape: Shape`.
- A sealed class with zero direct subclasses (probably not built out yet) or
  more than 256 (the most the check tracks).
- A union containing a native type (`Int`, `String`, `Array`, ...), an
  interface, or a type variable. No `when` can prove a whole native type is
  covered.
- A sealed class inside a larger union is not expanded into its subclasses; only
  the union's own members are required.

**What covers a member:**

- a bare class name or `nil` as a `when` value
- a top-level `Circle{}`, or an object pattern whose readers are all plain
  bindings or `_` (`Circle{radius: r}`)
- a superclass name: `when Shape` covers every member that is `Shape` or
  descends from it

**What doesn't:**

- an object pattern with a literal, pin, or nested pattern among its readers
  (`Circle{radius: 0}`), since it matches only some circles
- Array and Hash patterns, and a `Circle{}` nested inside one
- a guarded clause (`when Circle if ...`), since the guard can reject at run time

Comma-separated alternatives are judged one at a time. `when Circle{}, Square{}`
and `when Circle, Square` cover both, but `when Circle{r: 1}, Square{}` covers
only `Square`. Alternatives must bind the same names, so use `_` for a reader
the others lack: `when Coin{cents: _}, Select{}`.

## Ternary

```ruby
x = 5
x > 3 ? "big" : "small"                   # => "big"
x == 1 ? "one" : x == 2 ? "two" : "other" # => "other", right-associative
```

`cond ? a : b` binds looser than every binary operator, including `..`, `&&` and
`||`, but tighter than assignment, as in Ruby:

- `x = a ? b : c` is `x = (a ? b : c)`.
- `true || false ? "t" : "f"` is `(true || false) ? "t" : "f"`.
- Nested ternaries in the false branch associate to the right.

Both branches are expressions, so `x = 5` can't be a branch, but another `?:`, a
call, or a literal can.

To split a ternary across lines, end each line with the `?` or `:`:

```ruby
x > 3 ?
  "big" :
  "small"
```

## Method chains across lines

A line that starts with `.` continues the previous expression, so a long chain
can have one call per line. Blank lines and `#` comment lines may sit between
the links:

```ruby
names = users
  .select() do |user| user.active?() end
  # newest first
  .sort_by() do |user| user.created_at() end
  .map() do |user| user.name() end
```

`..` at the start of a line is still a range. A line that starts with `&.`
continues the chain too.

## Safe navigation

`receiver&.name(args)` calls `name` unless `receiver` is `nil`. Then the
arguments are not evaluated, and the whole call is `nil`:

```ruby
pets = {"rex": "Rex"}
pets["rex"]&.upcase()        # => "REX"
pets["tom"]&.upcase()        # => nil
false&.to_s()                # => "false", only nil short-circuits
```

- The receiver is evaluated once.
- Skipped arguments leave locals unchanged, including assignments inside them.
  Type facts after the call account for both paths.
- Each `&.` covers one call. In `a&.b().c()`, a nil `a` makes `a&.b()` nil, and
  `c` is then called on that nil, as in Kotlin. Write `a&.b()&.c()` to carry nil
  along.
- The result type is the method's return type joined with `Nil`, so a nil guard
  (`if name != nil`) narrows it. Inside the call, the receiver has its non-nil
  type.
- Writers work: `pet&.name = "Max"` assigns only when `pet` isn't nil. So do
  calls with blocks: `names&.map() do |n| n.upcase() end`.

## Endless methods

`def name(params) = expr` defines a method whose body is one expression, with no
`end`. The expression may start on the next line, after blank or comment lines,
which keeps a long body readable:

```ruby
def total_price(items, tax) =
  items.map() do |item| item.price() end.sum() * (1 + tax)
```

The parentheses after the name are required, as for any `def`.

The body may be a `raise`, which suits a method that subclasses must override. A
trailing condition makes it a guard that returns `nil` when the condition is
false:

```ruby
class Shape
  def area() -> Float = raise ArgumentError.new("subclass must define area")
end
def check(x: Int) = raise ArgumentError.new("negative") if x < 0

begin
  Shape.new().area()
rescue error: ArgumentError
  puts(error.message())  # prints: subclass must define area
end
check(3)  # => nil
```

## Compound assignment

```ruby
x = 10
x += 5    # 15
x -= 3    # 12
x *= 2    # 24
x /= 4    # 6
x %= 5    # 1

count = nil
count ||= 0    # count was nil, so this assigns: count is now 0
count ||= 99   # count is already 0 (truthy-or-falsy check, not nil check
               # -- see below), so this is a no-op: count stays 0

flag = true
flag &&= check_something()  # only evaluates/assigns if flag is truthy
```

`+=`, `-=`, `*=`, `/=` and `%=` mean `x = x <op> y`, with the same errors
(`x /= 0` raises `ZeroDivisionError`) and the same operator overloading.

`||=` and `&&=` short-circuit. The right side runs, and the assignment happens,
only when the current value doesn't already decide the result:

- `x ||= y` skips `y` when `x` is truthy.
- `x &&= y` skips `y` when `x` is falsy.

Only `nil` and `false` are falsy, so `count ||= 99` does nothing once `count` is
`0`.

Targets:

- a local, an `@ivar`, or a `@@cvar`
- an index: `arr[i] += 1`, `hash[k] ||= default`. The index expression is
  evaluated once.
- an attribute: `counter.count += 1` (see
  [writer-call assignment](#writer-call-assignment-sugar))

## Writer-call assignment sugar

```ruby
class Author
  attr_accessor name: String
end

ada = Author.new()
ada.name = "Ada Lovelace"   # sugar for ada.name=("Ada Lovelace")
puts(ada.name())            # => "Ada Lovelace"
```

Declare attributes with a name and type, `attr_accessor name: String`, not a
Symbol. `attr_accessor :name` is an error that says so.

`receiver.attr = value` is another spelling of the writer call
`receiver.attr=(value)`. It reaches any writer, hand-written or generated.

- Its value is whatever the writer returns. A generated writer returns the value
  it was given; a hand-written one may return anything.
- The receiver can be any expression: `Author.new().name = "Ada"`,
  `book.author().name = "Ada"`.
- The right side parses like any assignment's, so `attr = [1, 2, 3]` is an array
  literal.

Compound assignment works through a reader and writer. `counter.count += 1` calls
`counter.count()`, applies `+`, and passes the result to `counter.count=`. The
receiver is evaluated once, and the value is the new value. `label ||= "x"` and
`ok &&= y` call the writer only when they evaluate the right side.

## Multiple assignment

```ruby
def min_max(values)
  [values.min(), values.max()]
end

lowest, highest = min_max([3, 1, 4, 1, 5])
[name, [x, y]] = ["origin", [0, 0]]
[head, *tail] = [1, 2, 3] # tail is [2, 3]
```

`t1, t2, ... = expr` unpacks one Array across several targets. It suits
functions that return `[a, b, ...]`.

- Targets can be locals, `@ivar`s, or `@@cvar`s, mixed freely. Each behaves as
  in a single assignment.
- The right side must be an Array. A Hash, for instance, raises `TypeError`.
- Its length must match the number of targets exactly, or it raises
  `ArgumentError`. Ruby pads with `nil` and drops extras; d6 reports the mismatch
  instead.

### Nested and rest patterns

- Brackets nest: `[head, [left, right]] = value`. Each level must be an Array of
  exactly the written length. The outer brackets are optional:
  `head, [left, right] = value`.
- Any level may have one rest target: `[head, *middle, tail]`. It takes a fresh
  Array of the elements between the fixed prefix and suffix, which may be empty.
- The whole shape is checked before anything is assigned, so a failure never
  leaves targets half-updated.

### Hash patterns

`{"name": name, "meta": {"id": id}, **remaining} = value` unpacks a Hash.

- The right side must be a Hash.
- Each written key must be present; extra keys are allowed.
- `**remaining` gets a fresh Hash of the extra entries.
- Nested patterns are checked before anything is assigned.

### Other targets and sources

- A comma-separated right side works: `a, b = 1, 2` is `[a, b] = [1, 2]`, with
  each expression evaluated once, left to right.
- Indexed targets work at any depth: `[head, matrix[row][column]] = value`.
- Member writers work: `[record.name, grid[row].score] = value`. Members along
  the path are called as readers, and the last one as a writer.
- Receivers and indexes are evaluated left to right. The final writes wait until
  the whole pattern has been checked.

## Numbers

```ruby
x = 3
y = 2.5
x + y        # => 5.5, Int auto-promotes to Float
x == 3.0     # => true, Int and Float compare by value
-y           # => -2.5
to_f(x)      # => 3.0
to_i(y)      # => 2
```

`Int` has no size limit. Arithmetic that overflows 64 bits promotes to an
arbitrary-precision Int, as in Ruby or Python, and so does negating the smallest
64-bit Int. `is Int` and arithmetic work the same on promoted values. `Float` is
an IEEE-754 double.

### Literals

- A literal past 64 bits (`18446744073709551615`,
  `0xFFFF_FFFF_FFFF_FFFF_FFFF`) is an arbitrary-precision Int.
- Float literals need a digit on both sides of the `.` (`2.5`, not `.5` or `2.`),
  so `5.abs()` is a method call.
- `_` separates digits: `1_234.567_8`.
- Ints can be hex, binary, or octal: `0xFF`, `0b1010_1010`, `0o17`.
- Exponents (`1e10`, `1.5e-3`, `2E+7`) always make a Float. An `e` without a
  valid exponent (`5e`) is left for the next token.
- A minus written against a number literal is part of it, as in Ruby:
  `-2.5.floor()` is `(-2.5).floor()`, which is -3. With a space
  (`- 2.5.floor()`) or before anything else (`-x.floor()`), it negates the whole
  call.

### Arithmetic

- `**` is exponentiation. It binds tighter than unary minus and associates to the
  right: `-2 ** 2` is `-4`, and `2 ** 3 ** 2` is `512`.
- Mixing Int and Float promotes the Int: `3 + 2.5` and `3 == 3.0` work as in
  Ruby or Python.
- Float division by zero follows IEEE-754: `1.0 / 0.0` is `Infinity`,
  `-1.0 / 0.0` is `-Infinity`, and `0.0 / 0.0` is `NaN`, which is unequal to
  everything, itself included.
- Int division by zero raises `ZeroDivisionError`.

Int `/` is **floored**, as in Ruby, not truncated as in C. `-7 / 2` is `-4`, and
`7 / -2` is `-4`, so `(a / b) * b + a % b == a` always holds.

`%` is **floored** too: the result takes the divisor's sign. `-7 % 3` is `2`, not
`-1`, and `-(10 ** 30) % 7` is `6`. It works on any mix of Int and Float.
`Int % 0` raises `ZeroDivisionError`, and `Float % 0.0` is `NaN`. Classes can
overload it like `+`.

For the truncating remainder, see `mod(a, b)` in
[Collections](collections.md#numbers-and-math).

### Conversions

`to_f` and `to_i` convert between the two.

- `to_i` raises `RangeError` for `NaN` and `Infinity`.
- A finite Float past 64 bits becomes an arbitrary-precision Int.
- Type annotations stay strict: a parameter `x: Float` rejects an Int. Convert it
  with `to_f` first.

Floats always print with a decimal point (`3.0`, not `3`), so they look different
from Ints. They print the shortest decimal that reads back as exactly the same
value, including values that need all 17 significant digits.

### Numeric methods

```ruby
42.to_s()            # => "42", the same text interpolation produces
2.5.to_s()           # => "2.5"
3.to_f()             # => 3.0
2.9.to_i()           # => 2, truncating toward zero
7.abs()              # => 7; 1.5.abs() is 1.5
2.7.floor()          # => 2
2.1.ceil()           # => 3
2.5.round()          # => 3, halves round away from zero
2.345.round(1)       # => 2.3, a Float
1234.5.round(-2)     # => 1200.0
3.14159.floor(2)     # => 3.14; ceil(digits) likewise
```

- `floor`, `ceil`, `round()` and `to_i` return an Int, with `to_i`'s rules:
  `NaN` and `Infinity` raise `RangeError`, and large values promote.
- `round(digits)`, `floor(digits)` and `ceil(digits)` take an Int from -15 to 15
  and return a Float. They scale by a power of ten, so results carry ordinary
  binary floating-point error.
- `to_s` (and `to_s(base)` for bases 2 to 36), `to_i`, `to_f`, `abs`, and the
  bitwise operators `&`, `|`, `^`, `<<` and `>>` work on promoted Ints.
  `"ff...".to_i(16)` parses past 64 bits.

`Int` has three iteration methods that take a block:

```ruby
5.times() do |i|
  puts(i)          # 0, 1, 2, 3, 4
end
1.upto(5) do |i|
  puts(i)          # 1, 2, 3, 4, 5
end
5.downto(1) do |i|
  puts(i)          # 5, 4, 3, 2, 1
end
```

Each returns the receiver, as in Ruby. `Int` isn't a class and can't be reopened;
add methods with an `integer_name` function instead (see
[Prelude methods](collections.md#prelude-methods)).

## Ranges

```ruby
(1..5).first()         # => 1
(1..5).last()          # => 5
(1..5).include?(5)     # => true
(1...5).include?(5)    # => false, exclusive of the end
(1..5).length()        # => 5
(1...5).length()       # => 4
(5..1).length()        # => 0, reversed ranges are just empty
```

`1..5` includes `5`, and `1...5` excludes it. They are
`Range.new(1, 5, false)` and `Range.new(1, 5, true)`; `Range` is a plain class
in `lib/core.d6`.

`..` and `...` bind looser than every other binary operator, `&&` and `||`
included, as in Ruby: `1..n+1` is `1..(n+1)`, and `a > 0 .. b < 10` is
`(a>0)..(b<10)`.

`Range` includes `Enumerable`, so `select`, `count`, `any?`, `all?`, `map`,
`reduce` and the rest work on it:

```ruby
sum = 0
(1..5).each() do |x| sum += x end
sum                    # => 15
```

Ranges hold Ints only: the start must be an Int, and the end an Int or `nil`.
Any other type raises `TypeError`.

### Endless ranges

`1..`, with nothing after the dots, is an endless range: its end is `nil`.

- `arr[1..]` is everything from index 1 on.
- `case n when 90.. then ...` matches 90 and up.
- `(1..).each` runs until a `break`.
- `include?`, `first(n)` and `endless?` work. Methods that need the whole range
  (`to_a`, `length`, `last`, `step`, `reverse_each`) raise `RangeError`.

### Slicing with ranges

`arr[1..3]` returns a fresh Array of the selected elements, inclusive or
exclusive to match the range. Hashes don't take Ranges, as in Ruby.

- A negative bound counts from the end: `arr[1..-1]` drops the first element,
  and `arr[0...-1]` the last.
- The start is checked: `arr[10..20]` on a 3-element array raises `IndexError`.
  A start equal to the length is allowed and gives `[]`.
- The length is clamped: `arr[1..100]` is not an error.

Writing a slice (`arr[1..3] = [a, b, c]`) needs exactly as many elements as the
range covers, after clamping. d6 doesn't grow or shrink the array. A mismatch
raises `TypeError` and leaves the array untouched.

## inspect

`value.inspect()` is `to_s()` for debugging: it shows what a value *is* rather
than how it prints. It works on every value.

```ruby
["a", "b, c"].to_s()       # => "[a, b, c]"      (ambiguous)
["a", "b, c"].inspect()    # => "[\"a\", \"b, c\"]"
"line\n".inspect()         # => "\"line\\n\""   (quoted, escapes shown)
:ok.inspect()              # => ":ok"
{"k": [1, nil]}.inspect()  # => "{\"k\": [1, nil]}"
```

- Strings are double-quoted, with `\"`, `\\`, `\n`, `\t`, `\r`, and `\xNN` for
  other control bytes.
- A Symbol keeps its colon. Numbers, `nil` and booleans print as `to_s` does.
- Collections use the same layout as `to_s`, with each element inspected.
- An instance shows its fields, `#<Point x=1, y=2>`, and a cycle shows
  `#<Node ...>`.
- A class can define its own `inspect`, and collections holding it use that.
  `inspect` ignores a class's `to_s`; define both if you want both.

## Symbols

```ruby
status = :ok
status == :ok        # => true
status == "ok"        # => false, different kind entirely
to_sym("ok") == status # => true
```

`:name` is a Symbol: a small, immutable, name-like value, separate from
String. Symbols suit enum-like constants and Hash keys.

Symbols compare and hash by content, like Strings, so two separate `:ok` literals
are equal. Unlike Ruby, d6 doesn't intern them. Interning would keep every Symbol
alive for the rest of the process.

`to_sym(string)` turns a String into a Symbol. Going back, `puts`, interpolation
and `to_s` print a Symbol's bare name with **no** colon, as in Ruby, so
`to_sym("#{:ok}") == :ok`. A Symbol and a String of the same name print the same;
use [`inspect()`](#inspect) to tell them apart.

A colon starts a Symbol only when it isn't glued, with no space, to the end of an
identifier, digit, or closing `)`, `]`, `}` or `"`. So `x:Int` in a parameter,
`{"a":b}` in a Hash, and `rescue e:Type` keep their meanings even without spaces.
