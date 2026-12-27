# Classes, modules, and methods

[Language reference](syntax.md) · Previous: [Functions, closures, and calls](callables.md) · Next: [Gradual typing and exceptions](types-and-errors.md)

- [Constants](#constants)
- [Classes](#classes)
- [Sealed classes](#sealed-classes)
- [`struct` declarations](#struct-declarations)
- [Operator overloading](#operator-overloading)
- [Modules](#modules)

## Constants

Uppercase names assigned at the top level or in a class or module define
shared, write-once bindings:

```ruby
DEFAULT_LIMIT = 100
class Config
  LIMIT = 20
  def limit() = LIMIT
  def self.default_limit() = DEFAULT_LIMIT
end
puts(Config::LIMIT)
```

Functions and methods can read constants. An unqualified name is looked up in
this order:

1. the current class or module
2. its enclosing namespaces
3. its ancestors (superclasses and included modules)
4. the top level

So a namespace's constant shadows one with the same name outside it, and an
enclosing namespace's constant beats an inherited one:

```ruby
class Shape
  SIDES = 0
end
class Triangle < Shape
  def sides() = SIDES   # inherited: 0
end
puts(Triangle::SIDES)   # 0
```

- A subclass can redefine an inherited constant for itself (`SIDES = 3`)
  without changing the superclass's.
- `Config::LIMIT` names a constant explicitly, including from other files loaded
  with `require`.
- Top-level constants are shared by the whole loaded program, not private to a
  file.

Rules for assignment:

- A method may refer to a constant assigned later in the source, but the
  assignment must run before the value is read. Reading an uninitialized
  constant raises `RuntimeError`.
- Running the same constant assignment twice raises `RuntimeError`, and
  reassigning a constant is an error.
- Constants cannot be defined inside functions.
- Arrays and Hashes held by constants are **not frozen**; their contents stay
  mutable.

## Classes

```ruby
class Named
  def initialize(name)
    @name = name
  end
  def render(prefix)
    prefix + @name
  end
end

class LoudNamed < Named
  def render(prefix)
    self.name() + prefix
  end
end
```

Classes have `@ivar` instance fields, `initialize` as the constructor, single
inheritance with `<`, and `super(...)`.

Declare classes, structs, modules and interfaces at the top level, or inside another
class or module. Declaring one inside a `def` or a block is a compile error.

Inside an instance method, `self.` is optional when calling another method of
the same object. `render_row(item)` means `self.render_row(item)` when the class,
a superclass, or an included module has a `render_row` method, private ones
included.

- A top-level function of the same name takes precedence.
- Inside a module's instance method, `self` is whichever object included the
  module. The call dispatches on that object at run time, so the class's own
  method or an override answers.
- A name that no class or module defines is a compile error.

A program can reopen a built-in (prelude) class or module to add to it, as with
its own: `class Range ... def middle() ... end` or
`module Math ... def self.double(x) = x * 2 ... end`.

### Adding methods at run time

Classes are compile-time metadata, not heap values, but two calls change their
methods at run time:

- `ClassName.redefine_method(name, callable)` points an existing method at a new
  body. The callable's arity must match.
- `ClassName.define_method(name, callable)` adds a method under a new name.

Both take a "patch-factory" callable: a named nested function that captures no
variables and was compiled inside the same class. It is usually returned from a
`def self.x_factory()` that declares the nested `def` and ends with its bare
name:

```ruby
class Greeter
  def initialize(name)
    @name = name
  end
  def self.greet_factory()
    def greet()
      "hello, #{@name}"
    end
    greet
  end
end

g = Greeter.new("Ada")
Greeter.define_method("greet", Greeter.greet_factory())
g.greet()  # => "hello, Ada"
```

`define_method` fails when:

- the name already exists (use `redefine_method`)
- the callable captures a variable, or isn't a method of `ClassName` itself
- the class already has the maximum number of methods

The new method takes the callable's own arity. Every instance sees it at once,
including instances built before the call, because dispatch looks methods up by
class and name at call time.

Inside a class's own `def self.x` method, these calls act on whichever class
`self` is at run time:

- `self.new(...)` builds an instance of that class, so an inherited factory
  builds the subclass it was called on. A sealed class still refuses.
- `self.define_method`, `self.redefine_method`, and `self.compile_method` work
  on that class, so a base class can generate methods for each subclass:

```ruby
class Record
  def self.fields(names)
    names.each() do |name|
      self.define_method(name, self.compile_method(name, [], "self.data()[key]", {"key": name}))
    end
  end
end
class Book < Record
end
Book.fields(["title"])   # only Book gains #title
```

### `compile_method`

`define_method` needs a nested `def` written in the source.
`ClassName.compile_method(name, params, body_source, bound_values)` builds a
method body from a string instead. It compiles `body_source` as a method on
`ClassName` and returns a `Callable` for `define_method`:

```ruby
class Greeter
  attr_accessor name: String

  def initialize(name: String)
    @name = name
  end
end

class Holder[T]
  # A generic class's annotations can name its parameters; each instance's
  # own binding decides what the writer accepts.
  attr_accessor value: T

  def initialize(value: T)
    @value = value
  end
end

callable = Greeter.compile_method("greeting", ["prefix"], "prefix + self.name()", {})
Greeter.define_method("greeting", callable)

Greeter.new("Ada").greeting("Hello, ")  # => "Hello, Ada"
```

- The name may end in `=`, `?`, or `!` like any `def`. `"title="` makes a writer
  that `record.title = value` calls.
- `params` is a list of parameter names as Strings, with no types, defaults,
  splats, or block parameters.
- `body_source` can use `self`, call its methods, and read and write the class's
  existing `@fields`.
- It cannot add fields. Naming a field the class doesn't have raises
  `ArgumentError` before anything is installed, as does a syntax error.
- It compiles as its own program, so it cannot name another class or see the
  caller's locals.

Pass outside values through `bound_values`, a Hash of up to 8 entries. They
become extra trailing parameters that the method's callers never supply:

```ruby
callable = Other.compile_method("boxed_label", [], "formatter.wrap(self.label())",
  {"formatter": formatter})
```

`compile_method` makes instance methods only, not singleton methods. It has no
sandbox: the body runs as ordinary bytecode with full language access, like
Ruby's `class_eval`. Use it for metaprogramming you write yourself (see
`packages/active_record`'s `has_many`), never for untrusted input.

### `closure name() ... end`

A plain `def` nested in an instance method has no `self`, and the compiler refuses
`self`, `@ivar` and `super` in one. Nested directly in a `def self.x`, it is a
patch: it gets a real `self` when installed with `define_method` or
`redefine_method`, and `nil` if it's called directly.

`closure name() ... end` is an ordinary closure, called in place, that also
captures `self`, so it can use `@ivar` and `self.foo(...)`:

```ruby
class Widget
  def initialize(x)
    @x = x
  end
  def helper(n) = n * 2

  def run(value)
    closure inner()
      self.helper(value) + @x
    end
    inner()
  end
end

Widget.new(10).run(5)  # => 20
```

- It is legal only where `self` exists: inside an instance method or a
  class-owned `def self.x`. At the top level or in a plain top-level `def`, it
  is a compile error.
- In a `def self.x`, the captured `self` is the class, and `self.foo(...)`
  dispatches correctly. This works one level deep only, the same limit the
  patch-factory idiom has.
- Its value is an ordinary capturing Callable. It can't cross `Thread.new` (see
  [Threads](threads.md)) and can't be passed to `define_method` or
  `redefine_method`, which need capture-free callables.

Like a nested `def`, declaring a `closure` a second time in the same loop body
raises a `TypeError` at the second declaration.

### Reopening

A second `class Name ... end` (or `module Name ... end`) for an existing name
adds to it: new methods, new `@ivar` fields, new nested classes. The second
declaration can be later in the same file or in a file loaded with `require`:

```ruby
class Widget
  def initialize(name)
    @name = name
  end
  def name() = @name
end

class Widget
  def rename(new_name)
    @name = new_name
  end
end

w = Widget.new("ada")
w.rename("grace")
w.name()  # => "grace"
```

- Reopening only adds. Redefining an existing method is still a compile error
  (`duplicate or excessive method definition`).
- A `< Super` clause on a reopen is checked against the existing superclass.
  Omit it, or repeat the same one. A different one is a compile error
  (`superclass mismatch for reopened class`).
- Interfaces can't be reopened.

### `self` inside `def self.x`

In a `def self.x` method declared directly in a class (not a module),
`self.method_name(...)` dispatches on `self`'s actual class and walks its
superclass chain. A method shared on a base class reaches each subclass's
override:

```ruby
class Model
  def self.table_name()
    "model_default"
  end
  def self.describe()
    self.table_name()
  end
end

class Author < Model
  def self.table_name()
    "authors"
  end
end

Author.describe()  # => "authors" -- describe is inherited from Model,
                    # but self.table_name() still reaches Author's own
Model.describe()    # => "model_default"
```

`self` alone is the class itself. It compares with `==`, prints as its name, and
works anywhere a value does. `self.name()` and `self.to_s()` return the name as a
String unless the class defines its own singleton of that name.

`self` is one class value; a class name written anywhere a value goes is
another. Both can be stored, passed (to a `kind: Class` parameter, for one) and
called on; see [Classes as values](api/object.md#classes-as-values). Looking a
class up by a computed name and synthesizing classes at run time are out of
scope; see the roadmap's "Explicitly deferred" section.

Inside a class-owned singleton method, `self.foo(...)` and a bare `foo(...)` mean
the same thing. Both dispatch on `self`'s class at run time, so a subclass's
override wins and an inherited singleton method is found:

```ruby
class Greeter
  def self.greet(name) = prefix() + name
  def self.prefix() = "hello "
end
class Shouter < Greeter
  def self.prefix() = "HEY "
end
Shouter.greet("b")   # => "HEY b"
```

- The bare form needs a singleton method of that name on the class or a
  superclass, defined above or below the caller.
- A top-level function of the same name still wins.
- A name with no match is the usual `undefined function` compile error.

Module singletons (`def self.name` in a `module`) work differently. `self` isn't
available there, and `ModuleName.name(...)` resolves at compile time, since
modules have no superclass chain.

### Declaration order

Class singleton declarations are visible throughout the class body:

- A method or constant initializer can call a `ClassName.method(...)` defined
  later, and singleton methods can call each other recursively.
- Calls and bare method references both work this way, including with explicit
  generic arguments.
- Module functions (`module_function` and `def self.name`) support forward
  calls and references too, such as `Helpers.identity[Int](42)` or
  `Helpers.identity[Int]`. The final compile pass checks the signature.
- Forward calls accept keyword and spread arguments and trailing blocks.
  Defaults, generic inference, and parameter checks work as for earlier
  declarations.
- Duplicate definitions are still errors.

### Bare singleton method references

```ruby
class AuthorsController
  def self.show(request, context, params)
    # ...
  end
end

handler = AuthorsController.show   # no call -- a Callable[3] value
handler(request, context, params)  # invoked later, elsewhere
```

`ClassName.method` or `ModuleName.method` without `(...)` is a Callable for that
singleton method. It is a small wrapper with no captures that matches the
method's required, optional, and variadic arity.

- Variadic wrappers collect their arguments and forward them with a spread.
- Generic references take explicit bindings (`Tools.identity[Int]`), or save the
  enclosing bindings (`Tools.identity[T]` in a generic factory).
- With no captured values, these references and their type bindings can move
  between threads.
- A typed Callable parameter can supply the bindings instead. Without either, a
  bare unbound generic reference is a compile error.

### Bound instance-method references

`receiver.method` without `(...)` captures the receiver once and returns a
variadic Callable. Calling it does ordinary dynamic lookup and forwards every
positional argument, so overrides, inheritance, visibility, `method_missing`,
variadic methods, and native receivers behave as at a direct call.

- Explicit bindings are kept: `converter.identity[Int]` is a bound generic
  Callable.
- Bound method references are capturing closures, with the usual limit on
  passing those to `Thread.new`.

### Class variables

```ruby
class Counter
  def self.reset()
    @@count = 0
  end
  def initialize()
    @@count = @@count + 1
  end
  def self.count()
    @@count
  end
end

Counter.reset()
Counter.new()
Counter.new()
Counter.count()  # => 2
```

`@@cvar` is mutable storage shared by every instance method, `def self.` method,
and `initialize` call in a class. It is one slot per class, not per instance.

- An unassigned class variable reads as `nil`. There is no declaration step.
- The class body can set one (`@@count = 0` beside the `def`s). That runs once,
  where the class is defined, like a constant.
- Two classes' `@@x` never collide; each class has its own slot.
- Indexed assignment works on class and instance variables:
  `@current[key] = value` changes the Hash or Array in place.

In a `module`, `@@cvar` belongs to the module. Its `def self.` functions and the
instance methods it mixes into classes share the same variables. `@@cvar` outside
any class or module is a compile error.

Each thread has its own class variables: a copy of the ones the class body set,
and `nil` for the rest. So a `threads: N` server (see
`packages/gremlin/README.md`) can't share one counter across workers through a
class variable; each worker counts on its own. See [Threads](threads.md).

### Method visibility

`public`, `protected`, and `private` set the visibility of the methods that
follow them in a class or module. They also take existing method names:
`protected compare, token`.

- **Public** methods can be called anywhere.
- **Protected** methods take an explicit receiver only while an instance method
  of the declaring class hierarchy is running.
- **Private** methods can only be called on `self`, as `name()` or `self.name()`.

`respond_to?` reports public and protected methods, not private ones.

An account that compares balances with other accounts but never exposes them,
and keeps its formatting helper private:

```ruby
class Account
  def initialize(balance: Int)
    @balance = balance
  end

  def richer_than?(other: Account) -> Bool = balance() > other.balance()

  def statement() -> String = "Balance: #{format_cents(@balance)}"

  protected

  def balance() -> Int = @balance

  private

  def format_cents(cents: Int) -> String = "$#{cents / 100}.#{(cents % 100).to_s().rjust(2, "0")}"
end

savings = Account.new(1250)
savings.richer_than?(Account.new(900))   # => true
savings.statement()                      # => "Balance: $12.50"
begin
  savings.balance()
rescue error: TypeError
  error.message()   # => "protected method 'balance' called outside its class hierarchy"
end
```

<a id="object-utilities"></a>

### tap / dup / freeze / frozen? / respond_to? / public_send

```ruby
class Point
  def initialize(x, y)
    @x = x
    @y = y
  end
  def x() = @x
  def y() = @y
end

p1 = Point.new(1, 2)
p2 = p1.dup()          # a distinct instance, same field values
p1.respond_to?(:x)     # => true
p1.respond_to?(:zoom)  # => false
p1.public_send(:x)     # => 1

chained = [1, 2, 3].tap() do |arr|
  puts(arr.length())   # side effect, doesn't change the chain
end.push(4)
chained                 # => [1, 2, 3, 4]

point = Point.new(3, 4)
point.freeze()
point.frozen?()         # => true
point.dup().frozen?()   # => false -- dup never carries freeze over
```

A class's own method with any of these names always takes priority over the
built-in behavior.

#### `tap`

`tap` passes the receiver to a block and returns the receiver, not the block's
result. It works on any receiver, including primitives:
`5.tap() do |x| ... end`.

#### `dup`

`dup` returns a shallow copy: a separate Array, Hash, or Instance with the same
elements or fields. An immutable value (`Int`, `String`, `Symbol`, other
primitives) comes back unchanged.

Native resource types (`Regexp`, `Time`, `File`, `Socket`, ...) don't support
`dup`, since a shallow copy of them has no clear meaning.

#### `freeze` and `frozen?`

`freeze()` makes an Array, Hash, or Instance immutable and returns it, so it
chains. `frozen?()` reports whether it is frozen. On a frozen value, every
native mutation raises a rescuable `FrozenError`:

- `Array#push` and `#pop`
- `[]=` on an Array or Hash, with an index or a range
- an instance variable write

```ruby
values = [1, 2, 3].freeze()
begin
  values.push(4)
rescue error: FrozenError
  puts(error.message())  # => "frozen object cannot be modified"
end
```

Other Array and Hash methods either only read (`length`, `each`, `[]`, `slice`,
`keys`, ...) or are built on `[]=` and `pop`, like `delete_at`, so they raise the
same way. d6's collections have no in-place `!` methods: `sort`, `reverse` and
`uniq` return new collections.

- On a primitive, or an immutable `String` or `Symbol`, `freeze()` does nothing
  and `frozen?()` is always `true`.
- Native resource types don't support them, as with `dup`.
- `dup` **never** copies frozen status. A `dup` of a frozen value is unfrozen,
  as with Ruby's `dup` (as opposed to `clone`).
- Freezing is **shallow**. A Hash held inside a frozen value stays mutable.

#### `deep_freeze`

`deep_freeze()` freezes the receiver and every Array element, Hash key and
value, and Instance field reachable from it, then returns the receiver.

- It handles cycles, and deep structures can't overflow the C stack.
- It descends into values that were already shallowly frozen.
- Nested instances are frozen directly, without calling their own `freeze`. A
  class's own `deep_freeze` still wins for the receiver.
- Immutable values are left alone, and native resource types are skipped.

#### `respond_to?`

`respond_to?(name)` takes a Symbol or a String and checks whether the receiver's
class defines a method by that name. It is `false` for private methods, as in
Ruby, with no `include_private` argument. Any other argument type raises
`TypeError`.

- On a String, Array, Hash, Int, or Float it is `true` for a native method, a
  prelude method, or the program's own `string_x`, `array_x`, `hash_x`,
  `integer_x`, or `float_x` extension: `"abc".respond_to?(:upcase)`.
- Other native values (`File`, `Process`, a Socket) don't answer it.
- A module or class answers for its own `def self.` functions, and a class also
  for its superclasses' singleton methods. Instance methods don't count:
  `Point.respond_to?(:x)` is `false`. The compiler answers a Symbol literal at
  compile time and checks a computed name at run time.

#### `public_send`

`public_send(name, *arguments)` calls the method named by a Symbol or String. It
uses ordinary dynamic dispatch, including inheritance, overrides, variadic
methods, and `method_missing`.

Only public methods can be called. Private and protected methods are refused,
even when `public_send` is called from inside the class hierarchy. d6 has no
`send` that bypasses visibility, on purpose.

### `method_missing`

```ruby
class Ghost
  def method_missing(name, args)
    "called #{name} with #{args.length()} args"
  end
end

g = Ghost.new()
g.anything()        # => "called anything with 0 args"
```

`def method_missing(name, args)` runs when instance-method dispatch finds no
method of that name on the receiver's class or its ancestors. `name` is the
method as a Symbol, and `args` an Array of the call's arguments, not including
the receiver.

- A real method of that name, on any ancestor, always wins.
- It is inherited, so one on a superclass covers every subclass.
- Without it, a miss raises `NoMethodError`. If `method_missing` doesn't take
  exactly two required parameters, a miss raises `ArgumentError`.
- It covers ordinary method calls only, not operators, `to_s`, `super`, or
  singleton calls, which have their own fallbacks.

When the receiver has a method one or two edits from the missing name (a swapped
pair of letters counts as one), the error suggests it:
`undefined method 'brak' for an instance of Dog -- did you mean 'bark'?`.
Strings, Arrays, Hashes, Ints and Floats get the same hint from their built-in
methods and extension functions. Names under three characters get no hint.

## Sealed classes

```ruby
sealed class Shape
end
class Circle < Shape
  def initialize(radius: Int)
    @radius = radius
  end
end
class Square < Shape
  def initialize(side: Int)
    @side = side
  end
end
```

`sealed class Name ... end` marks a class whose subclasses form a closed set: a
sum type built from ordinary classes instead of an explicit `A | B` union.

- It works with an explicit superclass, generics, and interfaces.
- If any declaration of a class is sealed, the class stays sealed, even when a
  later reopening leaves the keyword out.

It has two effects:

- `Shape.new(...)` is a compile error (`cannot instantiate a sealed class
  directly`); only subclasses can be built. So every value typed `Shape` is one
  of its subclasses.
- A `case` on a value whose plain (non-union) type is a sealed class gets
  [exhaustiveness checking](core-syntax.md#exhaustiveness-checking) over the
  direct subclasses, as an explicit `Circle | Square` union does. That section
  lists which `when` forms count, and the two cases that skip the check: zero
  direct subclasses, or more than 256.

### Why it isn't a module boundary

In Kotlin or Rust, sealed types stop code compiled separately and later from
adding a subclass that an exhaustive `case` never handled. d6 has no such
consumer. `require` splices every file into one source before lexing, and every
program is compiled whole, fresh, on each run. The subclasses that exist at
compile time are the complete set, so `sealed` is an author's promise plus the
one restriction that makes matching direct subclasses sound.

## `struct` declarations

```ruby
struct Point(x: Int, y: Int)
end

p1 = Point.new(1, 2)
p2 = Point.new(x: 1, y: 2)
p1.x()               # 1
p1 == p2              # true
p1.to_s()             # "Point(x: 1, y: 2)"
```

`struct Name(field: Type, ...) ... end` declares an ordinary class with one field
per member and generates four kinds of method:

- **`initialize`** checks each argument against its field's type and assigns it,
  in order. `Point.new(1, 2)` and `Point.new(x: 1, y: 2)` both work, as with a
  hand-written `def initialize(x: Int, y: Int)`.
- **A reader per field** (`x` and `y` above), as `attr_reader` would make, with
  the declared type.
- **`==(other)`** is `true` only when `other` is exactly the same class and every
  field is `==`. An unrelated type, another class, or a subclass instance gives
  `false`, never an error.
- **`to_s()`** gives `"Point(x: 1, y: 2)"`: the class name, then each field as
  `name: value.to_s()`.

Fields added later are covered too:

- A plain class that inherits from a struct and adds fields (an `@tag` its
  `initialize` sets, say) gets its own generated `==` and `to_s` over every
  field.
- So does a struct whose body assigns fields beyond the declared ones.
- A hand-written or included `==` or `to_s`, in the class or any class between it
  and the struct, is kept instead, and its subclasses inherit it.

### Generic structs

A generic struct declares one or two parameters before the field list:

```ruby
struct Result[T](value: T, error: String | Nil)
end

result = Result.new(42, nil)
explicit = Result[Int].new(value: 42, error: nil)
puts(result.value())
puts(result == explicit)
```

- Generated initializers and readers check fields against the instance's
  binding. Construction infers or takes explicit arguments, as generic classes
  do.
- Generated `==` compares class and field values, not type arguments.
- Generic structs can't be reopened.

A generic struct can inherit an earlier struct with fixed, forwarded, reordered,
mixed, or wrapped parent arguments:

```ruby
struct Cell[T](value: T)
end
struct TaggedCell[T, U](tag: U) < Cell[T]
end

tagged = TaggedCell.new(42, "answer")
puts(tagged.value())
puts(tagged.tag())
puts(tagged == TaggedCell[Int, String].new(42, "answer"))
```

- The generated constructor takes inherited fields first and new fields last.
- Parent field annotations are rewritten in the child's parameters, so
  `TaggedCell` infers `T` from `value` and `U` from `tag`.
- Inherited readers and methods keep the parent bindings. Generated `==` and
  `to_s` include every field.
- A repeated parent parameter shares one binding. Parameters used only by new
  fields need not appear in the parent arguments:
  `struct TaggedPair[T, U](tag: U) < Pair[T, T]` infers `T` from both inherited
  fields and `U` from `tag`.
- A generic child can extend a non-generic or fixed parent, and a non-generic
  child can fix a generic parent: `struct NamedInt(name: String) < Cell[Int]`.

### Structs with everything else

- `.freeze()` and `.frozen?()` work on instances, as on any object
  ([object utilities](#object-utilities)).
- A struct's class can appear in a `Type | Type` union and in
  [exhaustiveness checking](core-syntax.md#exhaustiveness-checking).
- A field's type may name the struct itself:
  `struct Node(value: Int, rest: Node | Nil)`.

### Struct bodies

A struct's body can add to the generated methods. It accepts the same lines as a
`class` body: `def`, `attr`, `attr_reader`, `attr_writer`, `attr_accessor`,
`attr_predicate`, `include`, `private`, `protected`, `public`, `alias_method`,
and `delegate`:

```ruby
module Greetable
  def greet() = "hi, #{self.name_for_greeting()}"
end

struct Point(x: Int, y: Int)
  include Greetable

  def name_for_greeting() = "point"

  def distance_squared_to(other)
    dx = @x - other.x()
    dy = @y - other.y()
    dx * dx + dy * dy
  end
end
```

A hand-written `def ==` or `def to_s` **replaces** the generated one, for a struct
that should compare on some fields only or print differently:

```ruby
struct Point(x: Int, y: Int, label: String)
  def ==(other) = other is Point && @x == other.x() && @y == other.y()
  def to_s() = "(#{@x}, #{@y})"
end
```

Everything else only adds. A `def initialize`, or a `def` or `attr` with a
field's reader name, is a compile error ("duplicate or excessive method
definition" or "attribute method is already defined"). Replacing the constructor
or a reader would break the field list.

### Struct limits

- **A superclass must be a struct declared earlier:**
  `struct Point3D(z: Int) < Point`. The parent's fields come first, and the
  generated `initialize` (`Point3D.new(1, 2, 3)`), `==` and `to_s` cover all of
  them. A field that repeats a parent's is a compile error.
- A plain class can be a parent only when it has no fields and no `initialize`,
  like a `sealed class Shape` whose variants are structs:
  `struct Circle(radius: Float) < Shape`. An ordinary `class` can still subclass
  a struct.
- **No reopening.** A second `struct Point(...)` is a compile error. There is no
  obviously right way to regenerate `initialize`, `==` and `to_s` for a changed
  field list.
- **Field types are required.** `struct Point(x, y)` is a compile error. The
  types give the readers real return types.
- A field can't be named `initialize`, `==`, or `to_s`.

## Operator overloading

```ruby
class Vector
  def initialize(x, y)
    @x = x
    @y = y
  end
  def +(other)
    Vector.new(@x + other.x(), @y + other.y())
  end
  def negate()
    Vector.new(-@x, -@y)
  end
  def ==(other)
    other is Vector && @x == other.x() && @y == other.y()
  end
  def x() = @x
  def y() = @y
end

Vector.new(1, 2) + Vector.new(3, 4)  # => #<Vector x=4, y=6>
-Vector.new(1, 2)                    # => #<Vector x=-1, y=-2>
```

A class can define `+`, `-`, `*`, `/`, `%`, `==`, `<`, `<=`, `>`, and `>=` as
ordinary instance methods, and `a + b`, `a == b` and so on call them. They are
inherited, overridable, reachable through `super`, and satisfy interfaces like
any method.

Unary minus (`-x`) is a method named `negate`, not Ruby's `-@`.

- Dispatch looks only at the left operand. With a plain `Int`, `Float` or
  `String` on the left and an instance on the right, `a + b` raises `TypeError`.
  There is no coercion protocol.
- `!=` can't be overloaded. It is always the negation of `==`, by truthiness, as
  in Ruby.
- Instances of a class without `==` compare by identity.

`<<` can't be overloaded (see below). `[]`, `[]=` and `<=>` can.

### `[]`/`[]=` indexing

```ruby
class Box
  def initialize()
    @data = {}
  end
  def [](key) = @data[key]
  def []=(key, value)
    @data[key] = value
  end
end

box = Box.new()
box["a"] = 1
box["a"]  # => 1
```

`x[i]` calls `x`'s `[]` method with one argument, and `x[i] = v` calls `[]=` with
the index and the value.

- `x[i] += v` and `x[a][b] = v` work without extra support; they are reads with
  `[]` and one write with `[]=`.
- The index is passed as is. A Range gets none of Array's slicing behavior.
- `x[i] = v` evaluates to `v`, whatever `[]=` returns, as in Ruby.
- A class with neither method raises `TypeError` on `x[i]` or `x[i] = v`.

### Native operators

User classes get operators only through their instance methods. A few native
types have operators built into the VM instead:

- **[`Time`](time.md)** supports `+`, `-` and comparisons.
- **`Int << Int`** is a left shift. The shift must be in `0..1048576` (else
  `RangeError`), and a result past 64 bits becomes an arbitrary-precision `Int`.
- **`Array << value`** pushes `value` and returns the array, so pushes chain:
  `arr << 1 << 2 << 3`.

`<<` binds tighter than comparisons and looser than `+` and `-`:
`1 + 2 << 3` is `(1 + 2) << 3`, as in Ruby. Any other left operand raises
`TypeError`. Other native types, such as `Hash`, `File` or `Regexp`, have no
operators.

`>>`, `&`, `|` and `^` are bitwise operators on `Int` only, not overloadable.

- They work on arbitrary-precision Ints, with Ruby's infinite two's-complement
  rules for negative numbers: `-1 & x` is `x`.
- `>>` is arithmetic, as in Ruby: `-8 >> 1` is `-4`. A shift past the width gives
  `0`, or `-1` for a negative value. A negative shift raises `RangeError`.
- A non-Int operand to `&`, `|` or `^` raises `TypeError`.
- All four share `<<`'s precedence.

`&` and `|` also appear in `&block` parameters, `do |x|` block parameters, and
`rescue` unions, but none of those are expressions, so they don't clash with the
operators.

### `<=>` and `Comparable`

```ruby
class Box
  include Comparable
  def initialize(size)
    @size = size
  end
  def <=>(other) = @size - other.size()
  def size() = @size
end

Box.new(1) < Box.new(2)                    # => true
Box.new(5).between?(Box.new(1), Box.new(10))  # => true
Box.new(15).clamp(Box.new(1), Box.new(10)).size()  # => 10
```

`a <=> b` returns `-1`, `0` or `1`, or `nil` for a pair with no ordering. Unlike
the other comparison operators, it never raises. It is built in for:

- `Int` and `Float`, including arbitrary-precision Ints and mixed operands.
  `NaN` on either side gives `nil`, as in Ruby.
- `String`, comparing bytes like C's `strcmp` and Ruby's `String#<=>`. For UTF-8
  text that is code point order, not locale order.
- any Instance whose class defines `<=>`.

Anything else gives `nil`, not `TypeError`: `Time`, an Instance without `<=>`, a
String compared with an Int, and so on.

String also has native `<`, `<=`, `>` and `>=` on the same byte comparison, so
`["banana", "apple", "cherry"].sort_by() do |s| s end` works directly.

`include Comparable` derives `<`, `<=`, `>`, `>=`, `==`, `between?`, and `clamp`
from `<=>`, as `Enumerable` derives its methods from `each`. An incomparable pair
still fails, one step later: `(self <=> other) < 0` becomes `nil < 0`.

## Modules

`module Name ... end` declares a module, and `include Name` copies its methods
into the class that includes it. This is mixin composition, not inheritance.

```ruby
module Slug
  def slug() -> String = self.title().downcase().split(" ").join("-")
  def self.normalize(text: String) -> String = text.strip().downcase()
end

class Post
  include Slug

  def initialize(title: String)
    @title = title
  end

  def title() -> String = @title
end

Post.new("Hello From d6").slug()     # => "hello-from-d6"
Slug.normalize("  Mixed Case ")      # => "mixed case"
```

- A class's own methods beat included ones, whatever the source order. `def ==`
  written before `include Comparable` still wins over Comparable's `==`.
- When two included modules define the same method, the later `include` wins.
- A struct's generated `==` and `to_s` are defaults, not own methods. An included
  Comparable's `==` replaces the generated one, while a hand-written `def ==`
  beats both.
- `super` reaches the superclass chain, not included modules.

`def self.name` inside a module declares a namespace function, not an instance
method. Call it as `Name.name(...)`, or as a bare `name(...)` inside the module.
A bare call from outside never reaches it, so `module Geometry ... def self.sqrt(x)`
doesn't hide the global `sqrt`.

A bare class or module name inside a module means the nearest one: a class or module
nested in the enclosing modules comes ahead of a top-level one with the same name, whether
each is a class or a module. Inside `module GraphQL`, `QueryCost` is `GraphQL::QueryCost`
even when the program also has a top-level `QueryCost`. Write `::`-qualified names
(`Other::QueryCost`) to reach another.

A module can be reopened like a class (see [Reopening](#reopening)). That is the
usual way to split a module's classes across files while keeping one entry point
for `require`.

Limits:

- up to 1,024 modules and, separately, 1,024 interfaces per program, counting the
  prelude and every required cut. Reopening doesn't use another slot.
- up to 255 modules directly included by one class or module.
