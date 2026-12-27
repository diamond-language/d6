# Kernel functions

[API reference](index.md) · Next: [Object](object.md)

These functions are called by name, without a receiver. A local variable or a
function of the same name takes precedence, so a program can shadow any of
them.

`raise`, `require`, `yield` and `return` are keywords, described in the
[language reference](../core-syntax.md).

## Output and input

### `print(value)`

Writes `value` to standard output, as interpolation shows it, with no newline.

When whatever reads standard output stops reading (`d6 prog.d6 | head`), writing raises
`IOError`; if nothing rescues it, the program ends quietly with status 141, as a C
tool killed by SIGPIPE does.

### `puts(value)`

Writes `value` and a newline to standard output. It takes one argument; an
Array prints as its `to_s` on one line, and `nil` prints as `nil`.

```ruby
puts("hello")
puts([1, 2])   # prints [1, 2]
```

### `p(value) -> Value`

Writes `value.inspect()` and a newline to standard output, then returns
`value`, so it can wrap an expression while debugging.

```ruby
total = p(1 + 2)   # prints 3
total              # => 3
```

### `warn(value)`

Writes `value` and a newline to standard error.

### `gets() -> String | Nil`

Reads one line from standard input without its line ending (`\n` or `\r\n`),
or returns `nil` at end of input.

`STDOUT`, `STDERR` and `STDIN` are the same streams as values; see
[Process, Signal, streams and IO](process.md#stdout-stderr-and-stdin).

## Program control

### `exit(status = 0)`

Ends the whole process at once with `status`, an `Int` from 0 to 255. Unlike
Ruby's `exit` it raises nothing: no `ensure` block runs and every other thread
stops. Another status raises `ArgumentError`, and a non-`Int` raises
`TypeError`.

### `sleep(seconds) -> Nil`

Pauses for `seconds`, an `Int` or `Float`, measured on the monotonic clock.
Trapped signals run their handlers during the pause without cutting it short,
and a supervisor's `stop` or sibling restart interrupts it. A negative,
infinite or NaN duration raises `ArgumentError`. A program's own `def sleep`
replaces this one. For a pause that a cancellation token can cut short, use
`token.sleep` from the `cancellation` cut ([cancellation](../cancellation.md#waiting)).

```ruby
start = Time.monotonic()
sleep(0.01)
Time.monotonic() - start >= 0.01   # => true
```

### `block_given?() -> Bool`

Inside a method that declares `&block`, whether the caller passed a block.

```ruby
def greet(&block)
  block_given?() ? yield("Ada") : "hello"
end

greet()                          # => "hello"
greet() do |name| "hi #{name}" end   # => "hi Ada"
```

### `debugger()`

### `breakpoint()`

Pauses here. Under the step debugger, the editor shows the paused line. Otherwise the
program prints where it is and its local variables, and waits for Enter. With standard input at
its end, as in most scripts and tests, it prints them and carries on. See
[debugging](../debugging.md).

## Conversions

### `chr(code) -> String`

The character with code point `code`, the same as `code.chr()`; see
[`Int#chr`](int.md).

```ruby
chr(65)   # => "A"
```

### `to_f(int) -> Float`

An `Int` as a `Float`. Any other argument raises `TypeError`; use
`String#to_f` to parse text.

```ruby
to_f(3)   # => 3.0
```

### `to_i(float) -> Int`

A `Float` without its fraction, rounding toward zero. Any other argument
raises `TypeError`; use `String#to_i` to parse text.

```ruby
to_i(-2.9)   # => -2
```

### `to_sym(string) -> Symbol`

The `Symbol` with this name.

```ruby
to_sym("ok") == :ok   # => true
```

## Numbers

### `abs(x) -> Int | Float`

The absolute value of an `Int` or `Float`.

```ruby
abs(-3)   # => 3
```

### `max(a, b) -> Int | Float`

The larger of two numbers.

```ruby
max(1, 2.5)   # => 2.5
```

### `min(a, b) -> Int | Float`

The smaller of two numbers.

```ruby
min(1, 2.5)   # => 1
```

### `mod(a, b) -> Int | Float`

The remainder of `a / b` with the sign of `a`. The `%` operator instead takes
the sign of `b`.

```ruby
mod(-7, 3)   # => -1
-7 % 3       # => 2
```

### `pow(base, exponent) -> Int | Float`

`base ** exponent`, the same as `base.pow(exponent)`: an `Int` for an `Int` base
and a non-negative `Int` exponent (exact, past 64 bits as needed), a `Float`
otherwise. Before 1.9 it always returned a `Float`.

```ruby
pow(2, 3)     # => 8
pow(2, -1)    # => 0.5
pow(2.0, 3)   # => 8.0
```

### `sqrt(x)`, `sin(x)`, `cos(x)`, `tan(x)`, `exp(x)`, `log(x)`, `tanh(x)`

The same as the [Math](math.md) functions of those names.

```ruby
sqrt(9)   # => 3.0
```
