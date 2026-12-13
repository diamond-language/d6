# Gradual typing and exceptions

[Language reference](syntax.md) · Previous: [Classes, modules, and methods](classes-and-modules.md) · Next: [Collections and Enumerable](collections.md)

- [Gradual typing](#gradual-typing)
- [Generic classes](#generic-classes)
- [Generic inheritance](#generic-inheritance)
- [The `Self` return type](#the-self-return-type)
- [Interfaces](#interfaces)
- [Checking calls](#checking-calls)
- [Narrowing](#narrowing)
- [Native type names](#native-type-names)
- [Runtime type queries](#runtime-type-queries)
- [Exceptions](#exceptions)

## Gradual typing

```ruby
def choose(flag: Bool, value: Record | Nil) -> Record | Nil
  if flag
    value
  else
    nil
  end
end

def checked(values: Hash[String, Int | Nil]) -> Hash[String, Int | Nil]
  values
end
```

Types are optional. The type system has:

- `name: Type` parameter annotations and `-> Type` return annotations.
- Unions separated by `|`.
- Generics: `Array[T]`, `Hash[K, V]`, and generic classes, structs and
  functions.
- `is` for runtime type tests.
- Structural interfaces, such as `Sized` and `Callable[n]`.

### Type aliases

Declare an alias at program scope with `type Name = Type`. Aliases expand
where an annotation or a type argument is resolved, including when the
declaration appears later in the program.

```ruby
type JsonValue = Int | Float | String | Bool | Nil | Array | Hash
type JsonObject = Hash[String, JsonValue]

def check(value: JsonObject) -> JsonObject = value
puts(check({"count" => 2})["count"])  # => 2
```

- An alias can name a union, an instantiated generic, or another alias.
- Names start with a capital letter and share the program-level type namespace.
- Names on the right resolve at program scope.
- Aliases take no type parameters, and a cycle is a compile error.

Aliases work in annotations and type arguments. Runtime predicates and class
inheritance take nominal type names.

## Generic classes

### Declaring type parameters

A class can declare one or two type parameters. They are inferred at
construction or supplied explicitly:

```ruby
class Box[T]
  def initialize(value: T)
    @value = value
  end
  def value() -> T = @value
  def replace(value: T)
    @value = value
  end
  def map[U](transform: Callable[[T], U]) -> Box[U] = Box[U].new(transform(self.value()))
end

box = Box.new(42)
box.replace(43)
puts(box.value())
box.replace("wrong")  # TypeError: expected Int, got String
```

Two parameters bind independently, including in generated struct readers:

```ruby
struct Result[T, E](value: T, error: E)
end
result = Result[Int, String | Nil].new(42, nil)
```

Specializing a two-parameter class or struct needs both arguments. Each stored
binding is invariant, and method parameters follow both receiver slots.

### Inferring bindings at construction

Construction infers `T` from the annotated constructor arguments, including
nested `Array[T]` and `Hash[String, T]` parameters. Several values contributing
to `T` form a union, as for generic functions.

The binding belongs to that instance. Every annotated instance-method argument
and return uses it, including through method references, `dup()`, and thread
copies. Another instance can bind a different type. Unannotated fields and
methods stay dynamic.

Generic instances keep their own arguments during inference:
`Box.new(Box.new(42))` binds `Box[Box[Int]]`. This also works through generic
functions, collections, both parameters of a generic struct, `dup()`, and thread
copies.

- Contributions of the same generic class must agree on its arguments.
- Conflicting bindings, and graphs beyond the runtime's capacity, raise
  `TypeError` instead of dropping an inner contract.

### Explicit bindings

`Box[Int].new(42)` supplies the binding before `initialize` runs. It works with
positional, spread, keyword, defaulted, and trailing-block arguments.

An explicit binding also allows construction when there is nothing to infer
from, such as `Box[Array[Int]].new([])` or a generic class with no initializer.
Without one, the constructor arguments must carry enough information. For
example, an empty `Array[T]` argument cannot infer its element type.

Nested bindings can be explicit too: `Box[Box[Int]].new(Box.new(42))`.

### Open bindings

The exception is a variable that only a callable with no declared return could
bind. That leaves it *open*. An open instance accepts any result and shows as
`Schema[?]`.

- Generic classes built from an open instance stay open too.
- An open instance does not satisfy a closed annotation like `Schema[Item]`,
  whose callers rely on checked results.
- To close it, declare the callable's return or write `Schema[Item].new(...)`.
- A subclass that transforms its parent's arguments (`Sub[T] < Base[Array[T]]`)
  cannot be left open and raises instead.

```ruby
class Schema[T]
  def initialize(builder: Callable[[Hash], T])
    @builder = builder
  end
  def build(row: Hash) -> T = @builder(row)
end

def build_open(row) = Item.new(row)
def build_item(row: Hash) -> Item = Item.new(row)
def first(schema: Schema[Item]) -> Item = schema.build({})

first(Schema.new(build_item))        # closed: T is Item, and each result is checked
first(Schema[Item].new(build_open))  # closed explicitly
first(Schema.new(build_open))        # TypeError: expected Schema[Item], got Schema[?]
Schema.new(build_open).build({})     # open: works, and promises nothing
```

### Parameterized annotations

```ruby
def read(box: Box[Int]) -> Int = box.value()
def identity[T](box: Box[T]) -> Box[T] = box

read(Box[Int].new(42))
read(identity(Box.new(43)))
```

A parameterized class annotation checks the stored binding, including in
return annotations and nested collection contracts.

- Annotations are invariant: a mutable `Box[Int]` is not a `Box[Int | String]`,
  or the other way round.
- Plain `Box` checks only the class.
- `is Box` also tests only the class. Parameterized `is` tests are not
  supported.
- Explicit method type arguments cannot override an instance's binding.

A parameter or return annotation may combine a type variable with other
members, as in `-> T | Nil`. A class type argument may not: `Box[T | Nil]` is
rejected.

### Generic methods on generic classes

An instance method can add its own parameters after the class's. `map[U]` uses
the receiver's fixed `T` and binds a new `U` on each call.

For example, `Box[Int].new(42).map[String](as_string)` returns a `Box[String]`
when `as_string` has the signature `(Int) -> String`. The original box stays a
`Box[Int]`.

- Omit `[String]` when a typed argument or callback signature can infer `U`.
- An unannotated trailing block can use an explicit method argument:
  `box.map[String]() do |value| value.to_s() end`.
- An explicitly specialized receiver also supplies its class argument to
  contextual block typing.

Limits:

- Explicit method arguments bind only method parameters. They cannot replace
  `T`.
- A method cannot redeclare its class's parameter name.
- Class and method parameters share a budget of eight type variables.

### Generic references

Bound method references take concrete type arguments and enclosing type
variables. `def reference[U](box) = box.echo[U]` returns a Callable that keeps
that call's `U` after `reference` returns.

- References made inside generic instance methods keep the receiver's slots and
  the method's slots separately.
- Their typed Callable contracts use these saved bindings, not a later caller's
  type variables.
- A bound reference that captures values has the usual thread-transfer limit
  for captured closures.

Module-function and class-singleton references keep enclosing bindings too:
`def reference[T]() = Helpers.identity[T]` returns a Callable specialized to that
call's `T`. These references capture no value cells, so threads can copy their
immutable type graphs as workers, arguments, or results. Supervised workers keep
the same saved type environment across attempts.

Top-level generic functions can be specialized as values:

- `identity[Int]` is a typed Callable, while `identity[Int](42)` calls the
  function.
- `def reference[T]() = identity[T]` saves the enclosing call's binding.
- A reference may come before the function's declaration. It keeps defaults,
  variadic parameters, and parameter names for keyword calls.
- These wrappers capture no value cells and move between threads like
  singleton references.

### What the compiler and editor know

The compiler keeps an exact scalar constructor binding. `Box.new(42)` carries
`Box[Int]` through assignments and chained calls, so `box.map(as_string)` keeps
`Box[String]` when the callback is typed. Keyword arguments and literal spreads
keep these facts too.

On a receiver with a known class argument, declared method returns substitute
that argument and the method's own type arguments.
`Box[Int].new(42).map[String](...)` carries `Box[String]`, and record
projections keep `Array[Model]` or `Array[String]`.

When the compiler cannot prove a type, it stays conservative:

- Broader input types, instances of non-generic classes, and inferred
  collection shapes give editor hints where they can be represented. Runtime
  checks still enforce the invariant binding.
- Unknown arguments, conflicting inferred shapes, and dynamic spreads give no
  fact.
- Inferred receiver facts are for the editor only and never remove runtime
  checks.

## Generic inheritance

Up to two class parameters work in directly declared instance methods and
generated struct fields.

### Fixing the parent's arguments

A concrete subclass can fix its generic parent's arguments:
`class StringBox < Box[String]`. It inherits the parent's fields and methods.
`StringBox.new("hello")` keeps `String` through inherited getters, overrides,
`super`, `dup`, and thread copies.

- Both parent arguments may be fixed, including nested types, native kinds, and
  Callable signatures.
- Further concrete subclasses inherit the same bindings.
- A concrete subclass cannot take new type arguments or infer replacements from
  its constructor values.
- Fixed arguments must be concrete and fit the bounded binding graph.

### Forwarding parameters

A parameterized subclass can forward its parameters instead:
`class Child[A] < Box[A]`, `class Result[A, B] < Pair[A, B]`, or
`class Swapped[A, B] < Pair[B, A]`.

- Parameter names may differ from the parent's.
- A child parameter may be used only by the child's own methods.
- Explicit or inferred constructor arguments bind the inherited slots.
  Inherited methods, `super`, method references, and further subclasses see
  those bindings in the right ancestor view.
- Constructor inference maps the parent's slots back to the subclass's
  declaration order, and reorderings compose across several levels.

### Wrapping parameters

A parent argument may wrap a parameter, as in
`class Collection[T] < Box[Array[T]]`. An inferred `Collection.new(["hello"])`
binds the child's `T` to `String` and the parent's `T` to `Array[String]`.

- Nested containers, class arguments, native types, and Callable signatures
  keep their metadata through this substitution.
- Wrapping composes with forwarding and reordered parents. Inherited
  constructors infer child parameters by matching the parent's argument
  structure.
- Two child parameters can combine into one parent argument:
  `class Entries[A, B] < Box[Hash[A, B]]`.

### Repeating a parameter

Repeated occurrences share one binding. `class Point[T] < Pair[T, T]` joins the
constructor values for both parent slots. `Point.new(1, "two")` binds `T` to
`Int | String` and shows `Pair[Int | String, Int | String]` to inherited
methods. Explicit specialization fixes that shared contract instead.

- Another occurrence can fill in for an empty collection. Inference from empty
  collections alone still needs an explicit argument.
- Repetitions can sit inside containers or Callable signatures.
- Contextual constructor blocks use the same ancestor view.

### Different parameter counts

Parent and child may have different numbers of parameters.
`class StringResult[T] < Result[T, String]` fixes the parent's second slot and
infers the child's `T` from the first. `StringResult.new(42, "error")` and
`StringResult[Int].new(42, "error")` both keep the parent view
`Result[Int, String]`.

- Fixed slots use their declared contracts, including for omitted defaults and
  empty collections.
- Constructor arguments cannot rebind fixed slots.
- Reordered and wrapped arguments compose with fixed slots.

### Child-only parameters

An ordinary class may add parameters its parent doesn't have.
`class Tagged[T, U] < Box[T]` can define `initialize(value: T, tag: U)`, call
`super(value)`, and infer both bindings from `Tagged.new(42, "label")`.

- An inherited constructor cannot infer a child parameter missing from the
  parent view. If `Tagged` inherits `Box`'s constructor, write
  `Tagged[Int, String].new(42)`.
- A parameterized class can inherit a non-generic or fixed parent:
  `class Labelled[T] < StringBox` keeps `StringBox`'s fixed bindings while its
  own constructor infers `T`.
- Missing or empty-only witnesses fail instead of dropping a child binding.

Structs support the same parent mappings. Their generated constructors
specialize inherited field annotations and can infer extra child parameters from
new fields, which need not appear in the parent arguments. See
[generic struct inheritance](classes-and-modules.md#struct-declarations).

### Reopening a generic class

A later `class Box[T]` block reopens `Box` and adds methods that see `T` like the
first block's do. The reopen may also leave the brackets off
(`class Box ... end`); the parameters stay in scope. Renaming or adding
parameters is an error: `class Box[U]` after `class Box[T]` reports
"reopened generic class must keep its type parameter: Box[T]", and a non-generic
class cannot gain parameters in a reopen.

```d6
class Box[T]
  def initialize(value: T)
    @value = value
  end
end

class Box[T]
  def get() -> T = @value
end

Box.new(3).get() # => 3
```

### Nested definitions

A `def` or `closure` nested in a generic method or function, without `[...]`
parameters of its own, can name the enclosing type variables. They bind to what
the enclosing call bound them to, and the nested callable keeps those bindings
when it is returned:

```d6
class Bag[T]
  def initialize(item: T)
    @item = item
  end

  def adder() -> Callable
    def add(other: T) -> Array[T] = [@item, other]
    add
  end
end

Bag.new(1).adder()(2) # => [1, 2]
```

Calling that `add` with a `String` raises `TypeError: expected Int, got String`.

### Limits

- Native types such as `Time`, and typed Callable signatures, work as explicit
  or inferred class arguments. Bindings keep native kinds, Callable arity,
  parameter types, and return types, through `dup` and thread copies.
- Rejected instead of weakened: class type arguments that combine a type
  variable with other members, repeated outer types with different arguments,
  conflicting invariant instance or Callable graphs, and contracts beyond the
  runtime binding graph's capacity.
- Calls keep their runtime checks.

## The `Self` return type

`-> Self` is an instance of the class a method was called on. It lets a method
shared through inheritance describe what each subclass gets back:

```ruby
class Model
  def self.find(id: Int) -> Self | Nil
    self.load(id)
  end

  def touch() -> Self
    @touched = true
    self
  end
end

class Author < Model
  def self.load(id: Int) = Author.new()
  def greet() -> String = "hello"
end

puts(Author.find(1).touch().greet())
```

In a `def self.x` method, `Self` is the class named at the call. In an instance
method, it is the instance's own class.

The result is checked when the method returns. A subclass instance passes, and
a sibling class or the class value itself raises `TypeError`. Returning `self`
from an instance method needs no check.

- `Self` can stand alone or join a union.
- It can't appear in a parameter, inside `Array[Self]`, or in an interface.
- A program's own type named `Self` takes priority.
- The check covers the class, not a generic class's type arguments, so a call on
  a generic class gives no type fact.
- A method declaring `Self` counts as unannotated for interface conformance.
- It has no return fact when the receiver's class isn't known, and runs in the
  interpreter whenever it has to check.

## Interfaces

```ruby
interface Named
  def name() -> String
end

interface Greeter < Named
  def greet() -> String
end
```

`interface Name ... end` lists method signatures without bodies. Any class
instance, or native String, Array or Hash, that has those methods satisfies it.

- There is no `implements` declaration.
- A value can satisfy any number of unrelated interfaces.

### Composing interfaces

`interface Sub < Base1, Base2` builds one interface from others. Their
signatures are copied into `Sub` at compile time; there is no runtime interface
hierarchy.

Redeclaring a name a base already provides, or two bases sharing a method name,
is a "duplicate interface method" error. Fix it by not repeating the signature.

### Native values

Native String, Array and Hash values satisfy interface methods with their real
methods: `strip`, `slice`, `to_i` and `split` on String, `push` and `pop` on
Array, `key_at` and `value_at` on Hash, `length` on all three, and so on.

Some native methods don't return one fixed scalar type: `pop`, `key_at`,
`value_at`, `String#index_of`. They satisfy an interface method with no return
annotation, but never one that requires a return type.

### Return annotations

To satisfy a `-> Type` interface method, the implementing method needs its own
explicit `-> Type`.

- An endless `def name() -> String = "Ada"` works.
- A bare `def name() = "Ada"` does not, even though d6 infers `String` for it.
  Inferred return types are only for editor tooling.

### Generic types and interfaces

Generic classes and structs satisfy interfaces through each instance's type
arguments. `Box[String]` satisfies `StringSource` below; `Box[Int]` does not:

```ruby
interface StringSource
  def value() -> String
end
struct Box[T](value: T)
end
def read(source: StringSource) -> String = source.value()
puts(read(Box.new("hello")))
```

- Conformance substitutes both receiver parameters through nested class,
  collection, and Callable signatures.
- Parameters are contravariant and returns covariant, including inside Callable
  types.
- A known incompatible specialization is a compile error. Unknown or symbolic
  receiver arguments keep runtime checks.
- `is Interface` checks the instance's actual bindings, including after `dup` or
  a thread copy.
- Unrelated generic methods don't prevent conformance.

A required method may have its own type parameters.
`identity[U](value: U) -> U` satisfies a method that takes and returns `Int`.

Each method variable joins the interface's input types into a union, including
inside collection and Callable signatures. So
`same[U](left: U, right: U) -> U` satisfies a method taking `Int` and `String`
and returning `Int | String`. Structurally equal inputs are merged, including
nested types. The fully specialized signature must then pass the variance
checks.

Restrictions:

- Receiver variables stay fixed, and an unrelated caller's variables cannot
  supply a witness.
- Return-only variables cannot establish a concrete return contract.
- Witnesses must fit the bounded type graph, including native kinds and typed
  Callable values.
- Incompatible Callable alternatives sharing a binding are rejected, not merged
  into a broader signature.
- Dynamically compiled method bodies from elsewhere are not specialized.
- A recursive check that cannot finish its proof is rejected.
- An unconstrained collection binding cannot promise a typed element contract.

## Checking calls

A call to a known top-level function is checked at compile time when the
compiler can prove an argument has the wrong type. `f("s")` for `def f(x: Int)`
is a compile error naming the parameter:
`argument 'x' of f: expected Int, got String`.

Anything short of proof is checked when the call runs, as a rescuable
`TypeError`. That covers a value whose type depends on a branch, an untyped
function's result, and a generic or variadic callee.

A bare `Array` or `Hash` says nothing about its elements. Returning an `Array`
where `Array[String]` is expected checks the elements at run time. Returning a
`Hash` there is a compile error.

## Narrowing

### Guards

A one-line guard that exits narrows everything after it:

- `return "none" if x == nil` leaves `x` non-nil below it.
- `raise ... unless x is String` leaves it a `String`.

The same holds for `break`, `next`, `redo`, and `retry` guards, and for the
block form of `if`. `x.is_a?(String)` is the same test as `x is String` and
narrows the same way.

### Truthiness

Only `nil` and `false` are falsy. For `name: String | Nil`, `if name` sees a
`String` in its body and `Nil` in its `else`. These narrow the same way:

- `unless name` and `return "none" unless name`
- `name ? greet(name) : "nobody"`
- `name && greet(name)`
- `greet(name) if name`

A `Bool` member stays in both branches, since `Bool` covers both `true` and
`false`. A trailing modifier or ternary narrows only its own body or branches;
on the next line the local has its declared type again.

### Combined conditions

`x is Foo && y is Bar` narrows both `x` and `y` where the whole condition is
true. `unless ... || ...` narrows both operands where the whole condition is
false. Nested and mixed `&&` and `||` compose the same way.

The opposite branches are not narrowed: the `else` of an `&&` and the `then` of
an `||`. `!(A && B)` says nothing simple about either operand, so d6 doesn't
guess.

## Native type names

Native values can be named in types: `Time`, `Fiber`, `Channel`, `Thread`,
`Supervisor`, `File`, `Socket`, `Listener`, `UDPSocket`, `TLSSocket`, `Regexp`,
`Tensor`, `SQLite3`, `Statement`, `PostgreSQL`, `MySQL`, `ProcessResult`,
`ProcessHandle`, `ProcessStream`, and `ProgramBuilder`.

They work in annotations, struct fields, unions (`Time | Nil`), `is`, and
`is_a?`. A program's own class of the same name takes precedence.

## Runtime type queries

`value.class()` returns the value's runtime class: `Int`, `String`,
`RuntimeError`, a user class, and so on. It prints as the same name that
"expected X, got Y" errors use, `to_s()` gives that name as a String, and it
works on every value, including native kinds.

`value.is_a?(Type)` tests against the same type grammar as `is` and
`rescue error: Type`:

- a class name, matching subclasses too
- an interface, checked structurally as above
- a built-in structural type such as `Sized`

```ruby
class Dog
end

interface Named
  def name() -> String
end

dog = Dog.new()
puts(dog.class())            # Dog
puts(dog.is_a?(Dog))         # true
puts(1.is_a?(Sized))         # false
puts("x".is_a?(Sized))       # true
```

The `Type` in `is_a?(Type)` is usually a type name resolved at compile time, as in a
`rescue` clause. It can also be a local variable holding a class: a class is a value
of type `Class` that can be stored, passed and called on (see
[Classes as values](api/object.md#classes-as-values)).

## Exceptions

```ruby
result = begin
  raise "boom"
rescue error: TypeError
  0
rescue final
  final + "!"
end
```

### `raise` and `rescue`

`raise value` accepts any value, not only `Exception` instances.

Unlike Ruby, `raise "boom"` raises the String itself, not a `RuntimeError`, so
`rescue error: StandardError` does not catch it. Raise
`RuntimeError.new("boom")` when callers should be able to rescue by class.

- `rescue name` binds the raised value, whatever it is.
- `rescue error: Type1 | Type2` matches by class, with subclasses, before
  binding. It takes up to eight types.
- `ensure` runs cleanup on normal completion, on an exception, and on an
  explicit `return`.

### Built-in exception classes

All are under `StandardError`, except `SystemStackError`, which subclasses
`Exception` directly:

- `RuntimeError`, `TypeError`, `ArgumentError`, `IndexError`,
  `ZeroDivisionError`, `RangeError`
- `FiberError`, `ThreadError`, `WouldBlockError`
- `IOError`, `RegexpError`, `JSONError`, `NoMethodError`
- the database drivers' `SQLite3Error`, `PostgreSQLError`, and `MySQLError`

### Rescue in `def` and `do` bodies

A `def` or `do` block body can take `rescue`, `else` and `ensure` clauses
without a `begin`, as in Ruby. The clauses cover the whole body, and `retry`
reruns it.

Retry keeps the current values of locals; it does not undo assignments. Locals
captured by a block stay shared across attempts, including captures made in a
`rescue` or `ensure` clause:

```ruby
def parse_port(text: String) -> Int
  port = text.to_i()
  raise ArgumentError.new("not a port: #{text}") unless port > 0 && port < 65536
  port
rescue error: ArgumentError
  warn(error.message())
  7000
end

parse_port("8080")   # => 8080

ratios = [1, 0, 2].map() do |n|
  10 / n
rescue error: ZeroDivisionError
  0
end
ratios               # => [10, 0, 5]
```

A body without these clauses compiles exactly as it would otherwise; d6 installs
a handler only for a body that has them.

### Exception objects

`Exception.new(message, cause)` takes up to two optional positional arguments,
read back with `.message()` and `.cause()`.

A subclass that overrides `initialize` with extra arguments reaches the built-in
constructor with `super(message)` or `super(message, cause)`:

```ruby
class ValidationError < StandardError
  def initialize(message, field)
    super(message)
    @field = field
  end
  def field()
    @field
  end
end
```

### Backtraces

`.backtrace()` returns an Array of `"chunk:line:column"` Strings, one per live
call frame.

- It is captured when `raise` runs, not when `.backtrace()` is called. It shows
  where the exception was raised even after those frames have returned.
- It is `nil` until the exception is first raised.
- Only the first raise records it. Raising the same exception again (`raise
  error` in a rescue clause, or a `rescue` whose types don't match) keeps the
  original.
- An uncaught re-raised exception's report adds `(raised at chunk:line:column)`.

Errors the runtime raises itself (`ZeroDivisionError`, `TypeError`, `IOError`,
...) work the same way: `.message()` is just the message, and `.backtrace()`
lists where the error happened and every frame it passed through.
