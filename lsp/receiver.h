#ifndef DIAMOND_LSP_RECEIVER_H
#define DIAMOND_LSP_RECEIVER_H

#include "compiler.h"

#include <stdbool.h>
#include <stddef.h>

/* Whether the preceding non-newline token is a dot. Distinguishes an explicit
 * receiver even when its class cannot be resolved; such a call must not fall
 * back to a same-named top-level symbol. stop_offset is the method name start. */
bool receiver_has_explicit_receiver(const char *source,size_t stop_offset);

/* Resolves the class(es) named by a `receiver.` expression's receiver,
 * for the forms the LSP understands (see docs/lsp.md): a literal class
 * name (`Author.find`), `self` inside an instance method or a
 * class-owned `def self.x` (wall 2, DIAMOND_VALUE_CLASS), a local
 * variable whose known type at its declaration was `ClassName.new(...)`
 * (DiamondScopeLocal.known_type, src/vm.h), or a parameter (or a local
 * initialized from one) given an explicit union annotation or representable
 * `if`/`unless`/ternary join (`x: Dog | Cat`, or
 * `x = flag ? Dog.new() : Cat.new()`, DiamondScopeLocal.known_type_set), an instance variable
 * whose assignments all agree on one class, or a call chain whose top-level
 * function/method links have explicit class return annotations. Grouping
 * parentheses around any supported receiver form are ignored. Repeated
 * indexing from a local typed as a nested `Array` resolves its eventual class;
 * the same is true for a structurally known non-generic top-level, singleton,
 * or single-class instance-method call result, plus a generic call whose class
 * bindings can be inferred from bare type-variable parameters or supplied
 * explicitly as plain class names or nested class-element `Array` shapes.
 * Qualified class names and qualified generic type arguments are supported,
 * including nested specializations and whitespace around `::`; every constant
 * path must match its full declaration name.
 * Inference also descends through matching parameterized shapes such as
 * `Array[T]`/`Array[Pet | Leaf]` and
 * `Hash[String, T]`/`Hash[String, Pet | Leaf]`.
 * Union receivers can supply an indexed method result when every candidate has
 * a structural array return that reaches known class elements after indexing.
 * Each candidate uses its own return graph and generic bindings; differing
 * element classes are combined, including through native Array transforms.
 * A module-qualified class name (`A::B`, any depth) is a literal class name, and
 * `Module.function(...)` resolves through the module's singleton methods.
 * Nullable Hash indexing remains unresolved, except as the receiver of `&.`
 * (safe navigation), which resolves the non-nil view. `Class.new()` is intrinsically an instance of
 * Class; all other links use the declared
 * DiamondFunction.return_type_set. Direct generic call chains substitute
 * explicit bindings when each binding is a class union, optionally nested in
 * `Array`, or infer a class-union binding from a bare type-variable parameter.
 * Every class-kind
 * union member is returned as a candidate only when all members are classes;
 * nullable or mixed primitive/class locals remain unresolved until a recorded
 * guard narrows them. Unknown/conflicting ivars and unannotated call returns
 * deliberately return 0 so callers fall back to their existing behavior.
 *
 * `source` is the raw, un-prelude-bundled open-document text (matching
 * what identifier_token_at already tokenizes in hover.c/definition.c).
 * `stop_offset` is a byte offset into it strictly before which every
 * token is considered part of the receiver expression: for hover/
 * definition, pass the method-name identifier's own span.start (the
 * cursor already sits on a complete identifier there); for completion
 * triggered right after `receiver.` (with the method name partially
 * typed or not yet typed at all), pass the raw cursor offset instead.
 *
 * On a match, writes up to `max_candidates` class indices into
 * `class_indices` (an index into chunk->classes each) and returns how
 * many -- 0 means no supported receiver form was found. Every candidate
 * shares one `is_singleton`: whether the receiver's method should be
 * looked up in each class's singleton_methods[] (self inside a
 * class-owned `def self.x`, or a literal class name -- always exactly
 * one candidate) or its ordinary methods[] (self inside an instance
 * method, or a local holding an instance or union of instances). A
 * caller only interested in the single-candidate case can just use
 * element 0 when the return value is 1. `max_candidates` should be at
 * least DIAMOND_MAX_UNION_TYPES (src/vm.h) to never truncate a real
 * union's own member count. */
size_t receiver_resolve_classes(const DiamondProgram *program,
        const DiamondChunk *chunk,const char *source,size_t stop_offset,
        size_t *class_indices,size_t max_candidates,bool *is_singleton);

/* Resolves the same receiver expression to a built-in value type for the
 * forms where it is known without running anything: a string, integer or
 * float literal, an Array or Hash literal, a local (or parameter) whose known
 * type at the cursor is String, Array, Hash, Int or Float, or a call whose
 * result type is known: a native method with one fixed result type
 * (`name.strip()`), a prelude extension function with a declared return type,
 * or a top-level function with a `-> String`-style annotation, applied to any
 * receiver of those forms (so `name.strip().` and `words.join(",").`). Writes that DIAMOND_TYPE_* to
 * `*builtin_type`; false means the receiver is not one of those. */
bool receiver_resolve_builtin_type(const DiamondProgram *program,
        const DiamondChunk *chunk,const char *source,size_t stop_offset,
        uint16_t *builtin_type);

/* The prelude function-name prefixes the VM probes, in order, when a method is
 * called on a built-in value of `builtin_type` (`items.foo` calls array_foo,
 * then enumerable_foo; see find_collection_extension and find_value_extension
 * in src/vm.c). Each is also tried under a `diamond_` prefix. Writes the count
 * to `*count`; nullptr for any other type. */
const char *const *receiver_builtin_prefixes(uint16_t builtin_type,size_t *count);

/* True iff a Hash dispatches `name` to an enumerable_ function (it shares only
 * these with Array; every other enumerable_ function is Array-only). */
bool receiver_hash_uses_enumerable(const char *name);

/* True for a prelude function that dispatches as a method of `builtin_type` but is not part of its
 * API: an internal helper (Array#-'s membership table) or a typed-call test fixture. Completion
 * leaves these out; calling one by hand still works. */
bool receiver_builtin_member_hidden(uint16_t builtin_type,const char *member);

/* True iff a lexical local (or parameter) named `name` is in scope at
 * `offset` -- the same innermost-shadow-aware lookup
 * receiver_resolve_local_type_set uses internally, exposed standalone
 * for a caller (lsp/references.c) that only needs to know whether an
 * identifier occurrence denotes a local rather than a global
 * function/class/module/interface of the same name, not the local's
 * type. */
bool receiver_name_is_local(const DiamondProgram *program,
    const DiamondChunk *chunk,const char *name,size_t name_length,size_t offset);

/* Resolves a lexical local at `offset` and returns its position-
 * sensitive structural type-set fact. The returned owner keeps the set index
 * in its proper per-function table; false means there is no structural fact. */
bool receiver_resolve_local_type_set(const DiamondProgram *program,
        const DiamondChunk *chunk,const char *name,size_t name_length,
        size_t offset,const DiamondFunction **owner,uint16_t *set_index);

/* A lexical local's single known type id at `offset` (Int, a class id, a
 * native id...), for a local with no structural type-set fact: `a = 1`
 * records DIAMOND_TYPE_INT but no set. False when nothing is known. */
bool receiver_resolve_local_known_type(const DiamondProgram *program,
        const DiamondChunk *chunk,const char *name,size_t name_length,
        size_t offset,const DiamondFunction **owner,uint16_t *known_type);

/* Walks `class_index` and its superclass chain (chunk->classes[i].
 * superclass, UINT8_MAX-terminated) for a method named `name` --
 * methods[] if is_singleton is false, singleton_methods[] if true. The
 * same algorithm lookup_method/lookup_singleton_method (src/vm.c) use
 * at runtime against a live DiamondClass*, mirrored here over the
 * compile-time chunk->classes metadata the LSP actually has. Returns
 * nullptr if no method by that name exists anywhere in the chain. */
const DiamondMethod *receiver_lookup_method(const DiamondChunk *chunk,
        size_t class_index,bool is_singleton,const char *name,size_t name_length);

/* The native object kind (DiamondObjectKind) of the receiver before the `.`
 * at `stop_offset`: a local annotated or assigned once from a built-in
 * constructor (`t = Time.now()`), or such a call itself. */
bool receiver_resolve_native_kind(const DiamondProgram *program,const DiamondChunk *chunk,
        const char *source,size_t stop_offset,uint8_t *kind);

/* The built-in namespace (`Time`, `File`, ...) named alone before the `.` at
 * `stop_offset`, written to `space`. False when that name is a local. */
bool receiver_resolve_builtin_namespace(const DiamondProgram *program,
        const DiamondChunk *chunk,const char *source,size_t stop_offset,
        char *space,size_t space_capacity);

/* The compiled module (user or prelude: `Math`, `JSON`) named alone before the
 * `.` at `stop_offset`. */
bool receiver_resolve_module(const DiamondProgram *program,const DiamondChunk *chunk,
        const char *source,size_t stop_offset,size_t *module_index);

/* For hover: the local spelled at source[offset..offset+name_length) holds a
 * class value (`kind = Point`, its only assignment), or a native object
 * (`t = Time.now()`, or annotated `t: Time`). */
bool receiver_local_holds_class(const DiamondProgram *program,const DiamondChunk *chunk,
        const char *source,size_t offset,size_t name_length,size_t *class_index);
bool receiver_local_native_kind(const DiamondProgram *program,const DiamondChunk *chunk,
        const char *source,size_t offset,size_t name_length,uint8_t *kind);

/* The class methods of built-in namespace `space`, up to `capacity` of them. */
size_t receiver_builtin_static_names(const char *space,const char **names,size_t capacity);

/* A program-level `type Name = ...` declaration in `source`. */
typedef struct ReceiverTypeAlias {
    DiamondSpan name;
    /* The declaration from `type` to the end of its line, trailing comment
     * and whitespace left out. */
    size_t declaration_start,declaration_end;
} ReceiverTypeAlias;

/* The first `type` declaration of `name` in `source`, by its tokens. */
bool receiver_find_type_alias(const char *source,const char *name,size_t name_length,
        ReceiverTypeAlias *alias);

/* The names of every `type` declaration in `source`, up to `capacity` of
 * them; returns how many there are. */
size_t receiver_type_aliases(const char *source,DiamondSpan *names,size_t capacity);

#endif
