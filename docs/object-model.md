# d6 object model

How the VM represents objects, fields, class variables and method calls, and where its
metaprogramming stops. For the language side, see [classes and
modules](classes-and-modules.md).

## Representation

Every garbage-collected allocation begins with a `DiamondObject` header: its kind, a mark bit
and the link in the allocation list.

An instance holds:

- a pointer to its class's metadata (`DiamondClass`), which never changes;
- a pointer to its current shape (`DiamondShape`), owned by the class;
- an owning chunk, set only for an instance that came from another program through
  `ProgramBuilder#run`, so its methods resolve against that program;
- a generic type binding, for instances of generic classes;
- its field count and the fields themselves, as `DiamondValue`s.

A class's metadata holds its name, optional superclass, method table and ordered table of
instance variable names. Classes belong to the compiled program, not the heap: a class
value is a small handle to it (see [Metaprogramming boundaries](#metaprogramming-boundaries)).

## Fields

- The compiler gives an instance variable a fixed offset the first time a method mentions it.
- A subclass starts from a copy of its parent's field table, so inherited fields keep their
  offsets.
- A new instance reserves room for every field its class knows, but starts at shape zero and
  extends its filled-in prefix as fields are written. Reading a field beyond that prefix gives
  `nil`.

Class methods use the offsets directly:

```text
GET_IVAR destination, receiver, field_offset
SET_IVAR receiver, field_offset, source
```

A module's methods can't know offsets, since each including class lays out its fields
differently. They use `GET_IVAR_NAME` and `SET_IVAR_NAME` with the field's name instead.

- Including a module adds its field names to the class, and nested includes carry theirs along.
  The same name in two places means the same slot.
- At run time the instruction finds the offset in the receiver's class, then takes the same
  shape and inline-cache path as `GET_IVAR` and `SET_IVAR`.

## Class variables

`@@name` values live on the VM (`DiamondVm`), not in instances or class metadata. The class
records only which slot each name maps to, just as it does for instance variables.

```text
GET_CVAR destination, class_index, slot
SET_CVAR class_index, slot, source
```

The class index and slot are constants fixed at compile time, so no receiver is needed.

Why the values aren't in the class metadata or inline in the VM:

- **Threads.** Class metadata is copied byte for byte into a new `Thread` ([threads](threads.md)).
  A value can point at a heap object, and that pointer would end up in another heap.
- **Stack space.** The VM struct sits on the stack under the whole interpreter call chain. The
  full table (one slot per field per class, about 128 KB) placed there turned the call-depth
  guard's clean "call stack overflow" into a real stack overflow.

So the table is allocated on the first `GET_CVAR` or `SET_CVAR`, and a program that never uses a
class variable pays nothing. Slots start as `nil`.

Each thread has its own class variables. A spawned thread gets copies of the ones a class or
module body set (`@@cache = {}` beside the methods); one set later, at run time, stays with
the thread that set it.

## Methods and calls

A method is an ordinary bytecode function with `self` in register zero and its parameters from
register one.

```text
INVOKE destination, receiver, method_name, argument_base, argument_count
```

- A call looks in the receiver's class's method table, then each superclass.
- Each call site caches up to eight class-and-method pairs, so a site that sees several receiver
  classes stays fast.
- `ClassName.new(arguments)` allocates an instance and calls `initialize` through the same
  lookup, so inherited constructors work. `initialize`'s return value is ignored; `new` returns
  the instance.
- `super(arguments)` records the class it was written in and the method name. Lookup starts at
  that class's superclass with the same receiver, so it never loops back into a subclass's
  override.
- In a class method (`def self.x`), `self` is the class itself, and calls on it dispatch on its
  actual class, so a subclass's override wins ([details](classes-and-modules.md#self-inside-def-selfx)).

## Garbage collection

- Instances trace every field. Class metadata outlives the VM, so it isn't marked.
- Arrays and hashes can nest into any graph and are traced recursively.
- Class variables are roots of their own: the collector marks the written part of the VM's table
  directly, and skips it when it was never allocated.

## Metaprogramming boundaries

Implemented:

- runtime shapes and per-site method caches (above);
- modules and mixins, singleton classes and visibility (see
  [the design notes](internal/design.md));
- `ClassName.define_method(name, callable)` to add a method, and
  `ClassName.redefine_method(name, callable)` to point an existing one at another compiled
  function;
- `ClassName.compile_method(name, params, body_source, bound_values)`, which compiles a method
  body from a source string into a separate small program and returns a `Callable` for
  `define_method` ([classes and modules](classes-and-modules.md), and the design notes'
  "Runtime method synthesis").

Not implemented:

- **General `eval`.** `compile_method` only makes method bodies with no captures, never code
  running in the caller's scope.
- **Classes made at run time.** A class is a value of type `Class` that can be stored, passed and
  called on ([classes as values](api/object.md#classes-as-values)), but a program can't build a new
  class while it runs or look one up from a computed name. The roadmap's "Explicitly deferred"
  section says why.
