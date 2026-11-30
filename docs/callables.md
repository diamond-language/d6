# Functions, closures, and calls

[Language reference](syntax.md) · Previous: [Core syntax and values](core-syntax.md) · Next: [Classes, modules, and methods](classes-and-modules.md)

- [Functions and closures](#functions-and-closures)
- [Tail-call optimization](#tail-call-optimization)
- [Blocks](#blocks)
- [Callable contracts](#callable-contracts)
- [Method references](#method-references)
- [What the compiler infers at calls](#what-the-compiler-infers-at-calls)
- [Keyword arguments](#keyword-arguments)
- [Variadic parameters](#variadic-parameters)
- [Call-site spread](#call-site-spread)

## Functions and closures

```ruby
def make_adder(amount)
  def add(value)
    amount + value
  end
  add
end
add_forty = make_adder(40)
add_forty(2)
```

- `def` always needs parentheses, even with no parameters: `def foo()`.
- A nested `def` makes a closure that can capture enclosing locals.
- A top-level function's bare name is also a Callable value.
- Call a closure as `f(x)`. `f.call(x)`, Ruby's spelling, does the same, and
  `f.arity()` returns its parameter count.

### Generic function values

A generic function becomes a value when specialized: `identity[Int]` is a
Callable, while `identity[Int](42)` calls the function.

- An enclosing type variable works too: `def reference[T]() = identity[T]`
  returns a Callable that keeps that call's `T`.
- Specialized references keep defaults, variadic arguments, and parameter names,
  even when they come before the function's declaration.

A bare generic name can also take its specialization from an expected typed
Callable. `accept(identity)` specializes `identity[T]` to `Int` when `accept`'s
parameter is `Callable[[Int], Int]`.

- The expected type flows through nested Array and Hash literals, keyword and
  spread calls, constructors, and annotated returns.
- Optional and variadic signatures must accept the expected arity, and every
  type parameter needs a consistent binding.
- With no expected type, a bare generic function value infers its types afresh
  on each call.

For a generic instance method, the receiver's bindings fill in the expected
argument types first. `box.accept(identity)` can infer `Int` when `box` is a
`Box[Int]` and `accept` takes `Callable[[T], T]`.

- This works through inherited parent mappings, fixed subclasses, nested
  literals, keywords, and spread calls.
- Explicit method type arguments fill their own slots separately.
- Unresolved method variables give no hint, and nested calls restore the outer
  receiver's context.

Constructors use known class bindings the same way.
`Processor[Int].new(42, identity)` supplies `Int` to an initializer parameter
typed `Callable[[T], T]`.

- Fixed subclasses and fixed parent slots give the same context, with inherited
  arguments seen from the initializer owner's view.
- Positional, keyword, spread, and trailing-block forms all use these bindings.
  Nested constructor calls restore the outer context.
- Slots that still depend on constructor argument inference give no hint.

## Tail-call optimization

Ordinary recursion has a call-depth limit:

- about 9,600 levels in the main program, whether run by `d6` or built with
  `d6 build`. The main program runs on a 512 MiB stack, which
  `DIAMOND_MAIN_STACK_MB` changes.
- 150 levels inside a fiber or a thread, which have 8 MiB stacks.

Going past the limit is a clean `call stack overflow` error. A tail call runs in
constant stack space instead, however deep it goes:

```ruby
def sum(n, acc)
  return acc if n == 0
  return sum(n - 1, acc + n)  # a self-recursive tail call
end
sum(100000, 0)  # => 5000050000, not a stack overflow
```

This is an optimization, not syntax. It changes only how deep a qualifying call
can go, never what the program computes. A call that doesn't qualify is an
ordinary call with the ordinary limit, not an error.

### What qualifies

A tail call is `return foo(...)`, or a trailing `foo(...)` as the body's last
expression, with nothing done to the result. That includes a call ending a
branch of a trailing `if`/`else` or `case`, such as
`if n == 0 then true else odd?(n - 1) end` as the function's last expression.

`foo` must be either:

- the function that is running, or
- a function on a cycle of such calls with it: `even?` returning `odd?(n - 1)`
  while `odd?` returns `even?(n - 1)`, or any longer ring.

A tail call to a function that never calls back, such as a plain wrapper, stays
an ordinary call. Only calls that can recurse without bound are rewritten.

Generic and variadic functions qualify, and so do functions with different
arities or register counts on one cycle. Each in-place iteration takes its tail
call's arguments, as a fresh call would:

- A generic function infers its type variables again, so `T` may be `Int` in one
  iteration and `String` in the next.
- A variadic function collects the new call's extra arguments.
- A default parameter the tail call leaves out takes its default again.

### What doesn't qualify

These stay ordinary bounded recursion:

- **Non-tail recursion**, such as `1 + fib(n - 1)`, or anything else done to the
  result.
- **A tail call inside a `begin`/`rescue`/`ensure` block.** A live handler's
  resume point belongs to the current call, which reusing the call would break.
  This applies whether or not the handler would ever fire.

### Observing it

`DIAMOND_TRACE_TAIL_CALLS=1` prints how many calls ran in place when the program
exits. `--dump-bytecode` shows which call sites became `TAIL_CALL`.

One consequence is visible: a function that recurses forever with no base case,
written as a qualifying tail call, runs forever instead of eventually raising
`SystemStackError`.

## Blocks

```ruby
total = 0
[1, 2, 3, 4].each() do |x|
  total = total + x
end

doubled = [1, 2, 3].map() do |x|
  x * 2
end
```

`recv.method(args) do |params| ... end` passes an anonymous closure as the
call's last argument. It captures like a named nested `def`, just without a
name. It works the same on a top-level function: `apply(5) do |n| n * 2 end`.

The block fills the method's **last** parameter. A method whose last parameter
is something else, such as `def check(action: Callable[0], message: String = "")`,
can't take one. The compiler says so and suggests a `&block` parameter, which
takes the block whatever comes before it.

Blocks use `do ... end` only. There is no `{ ... }` form, and none is planned:
every other construct (`if`, `while`, `def`, `class`, `case`) ends with `end`,
and `{` already starts a Hash literal.

### `next`, `break` and `return`

`next` (or `next value`) ends the current call of the block:
`.map() do |x| next 0 if x < 0; x end`. Inside a loop within the block, `next`
continues that loop. A block's inferred result type includes the values of any
early `next`.

`break` and `return` in a block reach past it, as in Ruby:

```diamond
def first_negative(values: Array[Int]) -> Int | Nil
  values.each() do |v|
    return v if v < 0    # returns from first_negative
  end
  nil
end

found = [3, 8, 12].each() do |v|
  break v if v > 5       # ends the each() call; found is 8
end
```

- `break value` ends the call the block was passed to, which evaluates to
  `value` (`nil` without one).
- `return value` returns from the `def` the block is written in, checked against
  that def's `-> Type`.
- Both unwind every call in between and run their `ensure` clauses. `rescue`
  never catches them.
- Inside a loop within the block, `break` ends that loop instead.
- `return` in a block outside any `def` is a compile error; use `next`.

`break` or `return` raises a runtime error ("break from a block outside the call
it was passed to") when the block runs after its call has finished: stored and
called later, handed to a `Fiber`, or copied into a `Thread`. So does `break`
from a block passed on to another call, since it can only end the call it was
written for.

### Block parameters

Block parameters are bare names: no `: Type` annotations and no `= default`.
Write `do |x, y| ... end`, or `do ... end` for no parameters.

- A block with no parameters ignores what the method passes, so
  `3.times() do ... end` runs three times.
- Otherwise a block takes exactly as many parameters as the method passes.
  `{"a": 1}.each() do |key|` fails with
  `expected Callable[2], got Callable[1]` instead of dropping the value.
- Named closures and function references always need an exact match.

### Captured locals

A block sees every local visible where it is written, and shares each one it
reads with the enclosing code: an assignment on either side is seen by the
other. Locals the body never names are left out and cost nothing. Nested `def`s
capture every visible local.

`self` is captured too. In a block inside an instance or singleton method,
`self` is that method's receiver, as in a named nested `closure` (see
[Classes and modules](classes-and-modules.md)). A block outside any method has
no `self`, like top-level code.

### `&block` and `yield`

A function or method can bind its optional trailing block with `&block`.

- `yield(args...)` calls the bound block and takes any number of arguments.
- `block(args...)` and `block.call(args...)` make the same call.
- `block_given?()` reports whether a block was passed.
- Calling an absent block is an ordinary non-Callable type error.

Unlike Ruby, a method without `&block` does not take a block. Passing one is an
error that says to add the parameter, and `yield` in its body is a fiber yield
(see [Fibers](fibers.md)).

The parameter may have a Callable annotation, such as `&block: Callable[2]`. A
missing block is still valid, but a supplied one must match. If the annotation
has a return type, that becomes the compile-time type of `yield`.

## Callable contracts

A Callable annotation such as `Callable[[Int], Int]` is checked when a value is
passed: parameter count and any declared return.

A callable with no declared return, such as an unannotated function or block,
still satisfies a return contract. That lets code without annotations pass
blocks and functions to code with them. Its results are checked instead,
wherever the contract is relied on:

- calling the value, and `yield`
- the results of `map`, `flat_map`, `group_by` and `map_values`

```ruby
def twice(callback: Callable[[Int], Int]) -> Int = callback(callback(1))
def add_one(value) = value + 1
def describe(value) = "got #{value}"

twice(add_one)   # => 3
twice(describe)  # TypeError: expected Int, got String
```

An anonymous block whose last expression has a known type advertises that
return type for these checks.

A generic parameter that only such a callable could bind stays unbound and
accepts any result. In `Box#map[U]` called from an unannotated method,
`Box[U].new(...)` then takes its binding from the constructor's arguments, as
`Box.new(...)` does. A generic class's own variable can be left open the same
way (see [open bindings](types-and-errors.md#open-bindings)).

## Method references

`object.convert` without parentheses is a bound method reference, not a call,
where Ruby would call the method.

Passing an object's method where a function is expected, with the object
bound in:

```ruby
class Formatter
  def initialize(prefix: String)
    @prefix = prefix
  end

  def label(name: String) -> String = "#{@prefix}#{name}"
end

def apply_all(names: Array, transform: Callable[[String], String]) -> Array =
  names.map() do |name| transform(name) end

hashtag = Formatter.new("#")
apply_all(["d6", "web"], hashtag.label)   # => ["#d6", "#web"]
label = hashtag.label
label(name: "cli")                        # => "#cli"
```

A reference is never `nil`, is always true as a condition, and interpolates as
`#<Closure>`. So the compiler warns when one is:

- compared with `nil` (`box.label != nil`)
- used as a condition (`if box.label`)
- interpolated (`"#{box.label}"`)

Each of these almost certainly meant `box.label()`.

What a reference keeps:

- A fixed-arity bound reference keeps its declared parameter and return types.
- Explicit generic references such as `object.wrap[Int]` and
  `Factory.wrap[Int]` keep the substituted contract, so their results work with
  indexing, Callable arguments, and later calls.
- Resolved variadic bound methods keep their fixed leading parameters and
  declared return type.
- Bound Callable values accept keyword arguments with the method's parameter
  names.
- Omitted optional arguments stay omitted, so the original method evaluates its
  defaults instead of receiving `nil`. This holds when optional arguments come
  before `*rest` too.

A bare generic singleton or bound instance reference passed to a typed Callable
parameter gets its bindings from that parameter. This works for positional and
keyword arguments on functions, singleton methods, instance methods, and
constructors. A declared function return gives the same context to an endless
body, a `return` value, or the last expression of a longer body. Earlier
statements don't get it. A reference with neither kind of context needs
explicit bindings.

The context reaches into the elements of an expected `Array[T]` and the keys
and values of an expected `Hash[K, V]`. So `[Tools.identity]` can satisfy
`Array[Callable[[Int], Int]]` without writing `[Int]`.

Only dynamically unresolved bound methods stay untyped.

### Trailing blocks on Callable values and constructors

Callable values take a trailing `do ... end` block like named functions and
methods, including with a spread Array. The block becomes the last positional
argument.

Constructor calls take a trailing block for fixed and spread arguments. It is
the last argument to `initialize`, which must declare `&block` to bind it. For
keyword constructor calls, d6 matches the named parameters first, then puts the
block in `initialize`'s last slot.

## What the compiler infers at calls

This section lists the type facts the compiler and the editor carry through
calls. None of it changes what a program does: when the compiler can't prove a
type, the value stays dynamic and runtime checks apply.

### Block parameter types

At statically resolved function, singleton, instance-method, and constructor
calls, concrete parameter types in `Callable[[...], Return]` apply to the
`do |...|` parameters.

- Callable values whose parameters are typed Callables give the same context.
- Explicit generic bindings are substituted before the block body compiles.
- Omitted bindings are inferred when a concrete positional argument maps
  directly to a generic parameter. Fixed constructor calls infer `initialize`
  type variables the same way.
- Array and Hash literals give bindings for nested collection parameters.
- A spread Array of one element type gives its element type to generic
  parameters before a trailing block compiles.
- Keyword values infer generic bindings from their named parameter.
- Explicit generic arguments take precedence over all of these.
- Native collection blocks get their parameter types from the receiver: Array
  elements, `each_with_index` element and index, and Hash keys and values.

Mixed members that can be told apart form unions. Members with the same outer
type but different parameters stay separate alternatives, such as
`Array[Int] | Array[String]`; exact duplicates are invalid.

When the compiler can prove an expression breaks one of these annotations, the
error prints both complete types, for example `expected Array[Int], got String`
or `expected Callable[[Int], String], got Callable[[Int], Int]`.

### Return types at call sites

A statically resolved call to a non-generic function, singleton, or instance
method keeps its declared return type at the call site, including nested types.
A result declared `Array[Array[Int]]` can be indexed twice and used as an `Int`.
Fixed, spread, keyword, and trailing-block calls behave the same.

- A generic return type is filled in at compile time when explicit or inferred
  bindings resolve every type variable. Positional, keyword, and homogeneous
  spread arguments contribute bindings.
- Unresolved or conflicting bindings leave the result dynamic.
- Calling a value with a typed Callable return, and indexing a typed collection,
  carry their result types into the next expression.
- Inference follows typed Callable parameter and return contracts, even when the
  Callable sits inside an Array or Hash.

### Spread arguments and generics

- A spread Array gets the expected Callable context when all remaining
  positional parameters declare the same type.
- A spread *literal* maps each element to its own positional parameter, so
  different Callable contracts resolve independently. A dynamically sized spread
  of mixed types does not guess positions.
- Those positions take part in generic inference:
  `second[T, U](*["ignored", 42]) -> U` resolves `T` to `String` and `U` to
  `Int`, so the result is `Int` at the call site.
- Fixed arguments before and after a spread bind their generic parameters. A
  non-literal spread of one element type fills only the range between them.
- Keywords may follow a spread. Each keyword infers against its named parameter.
  A trailing block stays the last declared parameter rather than filling a gap
  left by a keyword.

### Union receivers and Callable unions

- On a union receiver, separately overridden methods still give block context
  when their parameter contracts are structurally identical. Any incompatible
  override leaves the block untyped.
- A union-receiver call keeps its generic result only when every candidate
  declares a matching signature. Identical returns share one type; different
  declared returns form a union.
- A Callable union keeps a return type when all arms agree structurally.
- A trailing block passed to a Callable union is typed when every arm declares
  the same nested Callable contract.
- A nested contract that satisfies every arm through contravariant inputs and
  covariant returns can also supply block context.
- Failing that, d6 may build parameter context from declared input types that
  accept every arm. If none exists, it uses a union of the arms' input types.
- Return context uses a declared subtype only when it satisfies every arm; d6
  doesn't infer intersections. Otherwise the block's body decides its return
  type.
- Inside the block, a method shared by every member of a built union keeps a
  structurally identical declared return for chained calls.

### Collection methods

Native collection methods keep element types:

- Indexing a union of typed Arrays joins their element types. Indexing a typed
  Hash union joins the value types with `Nil`.
- Array `first`, `last`, `min`, `max`, `min_by` and `max_by` give the element
  type. `find`, `delete_at`, and `pop` add `Nil`.
- `reverse`, `uniq`, `compact`, `sort`, `sort_by`, `select`, `reject`, `take`,
  and `drop` keep the element type inside an Array.
- Hash `keys` and `values` give Arrays of the key and value types.
- Fallback reads, `concat`, and `merge` join the argument types, for fixed and
  keyword calls.
- Typed callback returns decide the results of `map`, `flat_map`, `group_by`,
  and `map_values`. Callable-union returns are joined first.
- `partition`, `zip`, `each_slice`, `each_cons`, and `tally` keep their nested
  Array or Hash structure. A zipped pair includes `Nil` in the other Array's
  position, because shorter inputs are padded.
- `Array#sum` gives `Int` for Int elements and `Int | Float` for numeric
  elements that include Float. Other element types stay dynamic, since `+` may
  be overloaded.

### Mutation widens collection types

`push`, indexed assignment, and compound indexed assignment add the written
value's type to an Array's element type or a Hash's key and value types.

- An empty literal takes its nested type from the first known write, and later
  expressions and editor hover see that.
- A dynamically typed write, or one that would pass the eight-member union
  limit, drops the nested type. The outer Array or Hash kind stays known.
- Widening applies to a local captured by a nested closure too.
- Mutations inside blocks or nested definitions widen the enclosing local,
  whether or not the closure ever runs.
- A mutation one index deep off a plain local (`matrix[0].push(v)`,
  `grid[0][1] = v`) widens the local's own element type, so the editor sees
  `matrix` as `Array[Array[T | ...]]`. Two levels deep (`cube[0][0].push(v)`)
  is not tracked.

Aliases share mutation facts:

- Direct aliases of one Array or Hash share them. Reassigning a name detaches it
  from aliases of the old object.
- A name bound to different objects on different `if`, `case`, or loop branches
  detaches after the branches join, so a later mutation through it doesn't widen
  either branch's object. If every branch bound the same object, the identity
  carries across the join.

### Names assigned in branches

A name assigned inside an `if`/`elsif`/`else` branch, rather than to the `if`'s
result, gets a union across the branches.

- `if flag then x = 1 end; x` is `Int | Nil`. The branch that skips the
  assignment reads back `nil`, as at runtime.
- `if flag then x = 1 else x = "s" end; x` is `Int | String`.
- `case`/`when` and loop bodies work the same. `Nil` is added for each `when` or
  loop exit that doesn't bind the name, but not when every arm does:
  `case mode when 1 then picked = 1 when 2 then picked = "s" else picked = 2.5 end; picked`
  is `Int | String | Float`.

## Keyword arguments

```ruby
def move(x, y, speed = 1)
  # ...
end
move(3, 4)                    # positional
move(x: 3, y: 4)               # keyword, any order
move(3, y: 4, speed: 2)        # positional then keyword
```

A call can name its arguments instead of, or as well as, passing them by
position.

- Positional arguments come first. After the first keyword argument, the rest
  must be keywords too.
- Keywords can be in any order; the compiler matches each name to its
  parameter. Ordinary calls are reordered at compile time.
- When a spread comes before keywords (`move(*coordinates, speed: 2)`), the
  Array's values and the keywords are merged at runtime, once the Array's length
  is known.

A keyword argument can skip earlier defaulted parameters.
`def f(a, b = 2, c = 3) ... end` called as `f(1, c: 5)` runs with `b` at its
default, 2. Each skipped default expression runs and can read the parameters
before it.

- Leaving a required parameter unfilled is a compile error
  (`missing argument`), or a runtime error when a spread hides the count.
- A direct call that skips a default uses the same keyword dispatch as a call
  on a Callable value, so the JIT does not compile it the way it compiles a
  positional call. That matters only for a hot call.

Keyword arguments work on top-level functions, user-defined instance methods,
Callable values, constructors with a d6-defined `initialize`, and class and
module singleton methods. Dynamic calls keep keyword names until the target is
chosen at runtime. Native receiver methods use a central signature registry
([design notes](internal/design.md)).

## Variadic parameters

```ruby
def sum(*nums)
  total = 0
  nums.each() do |n| total += n end
  total
end
sum()           # => 0, nums == []
sum(1, 2, 3)    # => 6, nums == [1, 2, 3]

def announce(name, *titles)
  "#{titles.join(" ")} #{name}".strip()
end
announce("Ahab")                 # => "Ahab"
announce("Ahab", "Captain")      # => "Captain Ahab"
```

A trailing `*name` parameter collects extra positional arguments into an Array.
With no extra arguments, it is empty. It works on functions, instance methods,
singleton methods, and closures.

`*titles: String` checks each collected argument when the function is entered
and gives the body an `Array[String]`. The check also covers arguments passed by
spread or through a Callable. Type variables in the element annotation can be
explicit or inferred from fixed parameters.

- A parameter list has at most one variadic parameter. A trailing `&block` may
  follow it.
- A variadic parameter cannot have a default.
- A call written out in source takes at most 255 argument expressions, variadic
  or not (`too many call arguments`). Call-site spread is not limited this way,
  since its length is a runtime value.
- A declaration takes at most 32 parameters.

A variadic function satisfies `Callable[N]` for any `N` at or above its required
argument count, not only an exact match.

## Call-site spread

```ruby
def sum3(a, b, c)
  a + b + c
end
args = [1, 2, 3]
sum3(*args)          # => 6

def sum(*nums)
  total = 0
  nums.each() do |n| total += n end
  total
end
sum(*(1..50).to_a())  # => 1275, no argument-expression limit here
```

`foo(*array)` expands an Array's elements into positional arguments. It is the
caller-side partner of a variadic parameter.

**Targets:** direct functions, user-defined instance methods, Callable values,
constructors (`ClassName.new(*array)`), module and class singleton methods
(`Namespace.method(*array)`), and native receiver methods.

**Placement:**

- One spread argument can come before, between, or after fixed positional
  arguments. `foo(1, *middle, 4)` keeps left-to-right order.
- Keywords may follow the spread and any fixed suffix:
  `foo(1, *middle, last: 4)`. Collisions and gaps are reported at runtime,
  because the spread's length is dynamic. This works on d6-defined targets and
  native receiver methods.
- Explicit generic bindings combine with spread for functions and user-defined
  instance, class and module methods: `identity[Int](*values)`.

**Checks:**

- Arity and method visibility are checked against the Array's length at
  runtime. Too few or too many elements for a non-variadic target raise
  `ArgumentError`, with the usual arity message.
- A non-Array argument raises `TypeError`.
- Native receiver spreads share the ordinary 255-argument limit.

Built-in functions such as `Dir.mkdir_p` or `Time.utc` compile to fixed
instructions and take no spread; a compile error says so. `File.join` is the
exception, because it flattens Array arguments.

See the "Call-site spread" section of the [design notes](internal/design.md) for
how it works.
