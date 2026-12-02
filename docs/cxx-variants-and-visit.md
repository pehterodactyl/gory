# `std::variant` and `std::visit` — Rorke

**Reference, not a decision.** Nothing here binds the project; it explains a C++ mechanism the
project already depends on. The binding choice is
`decisions/0004-morphism-expressions-are-a-closed-variant.md`, which says *that* the AST uses a
variant and why. This note says *how* a variant works and how to get values back out of one.

Running examples are Rorke's own types. Every code block is either quoted from
`src/ast/print.cpp` or written for this note; none of it is a specification of code yet to be
written.

---

## 1. The problem a variant solves

An AST node is a value that is **one of a known set of shapes**. A morphism expression in
layer 0 is a reference, an identity, or a composition — three forms, fixed by the grammar, and
every walker over the tree has to do something different for each.

C++ has no built-in way to say "one of these three." What it has are three workarounds, and the
differences between them are entirely about *what happens when the set grows*, because that is
the event every AST eventually faces.

**A hand-rolled tagged union.** A `struct` holding an `enum Kind` and a `union` of the three
payloads. Works, and is what C compilers do. The cost is that nothing connects the tag to the
payload: reading `u.compose` after setting `u.ref` is undefined behaviour the compiler will not
mention, and lifetimes of non-trivial members (a `std::string`, a `unique_ptr`) must be managed
by hand with explicit placement-new and destructor calls.

**A virtual base class.** `struct MorphExpr { virtual ~MorphExpr(); }` with three derived
classes, held as `unique_ptr<MorphExpr>`. Type-safe, and the usual answer in a textbook. Its
property — the decisive one — is that the set is **open**: anyone can derive a fourth node, and
a walker that doesn't know about it still compiles. The failure shows up at runtime as a node
silently mishandled or a `dynamic_cast` that returns null.

**`std::variant`.** A tagged union the library manages: it tracks which alternative is live,
destroys the old one on assignment, and refuses to let you read the wrong one. The set is
**closed** — the alternatives are written in one place, in the type itself — and, with
`std::visit`, adding a fourth alternative makes every existing walker stop compiling until it
is handled.

That last sentence is the entire reason 0004 chose it. As `ast.hpp` puts it: *"an open hierarchy
would let a new node slip past a walker that silently mishandles it, and silence is the failure
mode this language can least afford."* A compiler whose job is to reject bad programs cannot
afford a tree-walk that quietly ignores a form it has never heard of.

The price is a central edit per layer. Adding `\eta_A` at layer 5 means editing `ast.hpp`, then
fixing every file the compiler then rejects. That is not a cost the variant imposes by accident
— it *is* the feature, stated as a cost.

---

## 2. What a variant actually is

```cpp
std::variant<MorphRef, IdMorph, Compose> alt;
```

A value of this type holds **exactly one** of those three, plus a small integer saying which.
Mental model:

```
 +------------------+-------+
 |  payload         | index |
 |  (largest of the |  0/1/2|
 |   three, reused) |       |
 +------------------+-------+
```

Consequences worth having in your head:

- **Size.** Roughly the largest alternative plus the discriminant plus padding — *not* the sum.
  A variant is as big as its fattest member, which is why `Compose` holding two `unique_ptr`s
  rather than two `MorphExpr`s matters for more than just recursion.
- **No heap allocation.** The payload is stored inline. The `unique_ptr`s inside `Compose`
  allocate, but the variant itself does not.
- **Always valid.** There is no "empty" state to check for. Unlike a pointer, a variant cannot
  be null, so no walker needs a null branch. (One exception, §9.)
- **Default construction** produces the *first* alternative, default-constructed, which requires
  that alternative to be default-constructible. Rorke never default-constructs an AST node, so
  this is trivia rather than a constraint — but it explains why the order of alternatives is not
  purely cosmetic.
- **Order is identity.** `index()` returns 0, 1 or 2 in declaration order. Nothing in Rorke
  should depend on those numbers, and §4 explains why.

### The alias-versus-wrapper asymmetry

`ast.hpp` makes two opposite choices, deliberately:

```cpp
struct MorphExpr { std::variant<MorphRef, IdMorph, Compose> alt; };  // a wrapper
using  Decl =      std::variant<ObjectDecl, MorphismDecl>;           // an alias
```

`MorphExpr` wraps because a wrapper is a **distinct nominal type**, and only a distinct type can
be forward-declared — which is what lets `Compose` hold `unique_ptr<MorphExpr>` before
`MorphExpr` is complete. An alias cannot be forward-declared; `using Decl = ...` needs every
alternative complete at that point.

`Decl` is an alias because nothing points at a `Decl`, so nothing needs it forward-declared, and
being an alias means `std::visit` applies to it directly.

**This is the one asymmetry that will bite you at a call site**, because the spelling differs:

```cpp
std::visit(visitor, d);        // Decl is the variant
std::visit(visitor, expr.alt); // MorphExpr CONTAINS the variant
```

Forget the `.alt` and the error is a wall of template text whose real content is "`MorphExpr` is
not a variant."

---

## 3. Getting the value out — the four weak ways

All four of these compile and work. They are listed so you recognise them in other people's
code and know why Rorke doesn't use them.

```cpp
// (a) Ask, then take. Two steps, and the second repeats the first's question.
if (std::holds_alternative<Compose>(expr.alt)) {
  const Compose& c = std::get<Compose>(expr.alt);
}

// (b) Take-or-null. One step, returns a pointer.
if (const Compose* c = std::get_if<Compose>(&expr.alt)) {
  // ...
}

// (c) Take and hope. Throws std::bad_variant_access if wrong.
const Compose& c = std::get<Compose>(expr.alt);

// (d) Switch on the raw index.
switch (expr.alt.index()) { case 0: /* MorphRef, allegedly */ ; }
```

(c) turns a logic error into an exception, which in a compiler means a crash where a diagnostic
belonged. (d) hard-codes declaration order, so reordering the alternatives silently reassigns
every branch — a refactor with no compile error and no test failure.

(a) and (b) are perfectly sound. The objection to them is specific and is **not** about
elegance:

```cpp
if      (holds_alternative<MorphRef>(e)) { ... }
else if (holds_alternative<IdMorph>(e))  { ... }
else if (holds_alternative<Compose>(e))  { ... }
// layer 5 adds Eta. This chain still compiles. Eta falls off the end.
```

An `if`/`else` chain is **not exhaustive and cannot be made exhaustive**, because the compiler
has no idea the chain was meant to cover a set. You have paid 0004's central-edit cost and
received nothing for it. That is the whole argument.

`get_if` remains the right tool for a genuine one-off question — "is this particular expression
a composition?" asked in isolation, not as one arm of a dispatch.

---

## 4. `std::visit`

```cpp
std::visit(visitor, variant);
```

**Visitor first, variant second.** This reads backwards from how it is said out loud ("visit the
variant with this visitor") and is the single most common ordering mistake.

The visitor is one object with a call operator per alternative. `std::visit` reads the index at
runtime, then calls the branch whose parameter matches the live alternative. Roughly: a jump
table generated from the overload set.

### How the exhaustiveness guarantee actually works

Worth being precise, because the guarantee is the reason for all of this and it is easy to
destroy by accident.

`std::visit` is required to be well-formed **for every alternative the variant can hold**. The
compiler instantiates a call for each one, and if the visitor cannot be invoked with some
alternative, that is a compile error — not a runtime surprise, not a warning.

So adding `Eta` to `MorphExpr` breaks every `std::visit` over it, immediately, at every call
site, by construction. That is the property. It survives only while every branch names a
**concrete** parameter type:

```cpp
void operator()(const Compose& e) const;  // matches Compose and nothing else
void operator()(const auto& e) const;     // matches EVERYTHING — guarantee gone
```

A generic branch is a template that accepts any alternative, present or future, so the visit
stays well-formed forever and the new form is silently absorbed. `ast.hpp` forbids it in as many
words: *"a generic `[](auto&)` branch compiles against anything and so throws away the
exhaustiveness that is the entire reason for the variant."*

The same header adds the corollary most people get wrong: **spell out one branch per
alternative even when two bodies are identical.** Collapsing two identical bodies into one
generic branch converts a checked claim into a hope.

### Return types

`std::visit` returns what the branches return, and **every branch must return the same type.**
Not merely convertible to a common type — the same type, or the visit is ill-formed.

`print.cpp`'s visitors all return `void`, so this never comes up yet. It will the moment a pass
computes something per node — a typing pass whose branches return `const ObjectDecl*`, say. If
two branches disagree (`nullptr` in one, `0` in another), the error points at the `visit` call
and not at the branch that was wrong.

### More than one variant

`std::visit` takes any number of variants and dispatches on the combination:

```cpp
std::visit(v, lhs.alt, rhs.alt);  // 3 x 3: the visitor needs nine branches
```

An earlier version of this section said nothing in layer 0 wants this, and guessed that the
first caller would be a pass comparing two expressions structurally. The guess was right about
*which* pass — §6's normalizer, which both composes two normal forms and compares two of them
— and the conclusion still holds. Both functions are better written with a single visit,
and the reasons are worth having, because "two variants, so visit two variants" is the obvious
move and it is wrong twice for two different reasons.

**Composing two normal forms: nine cells, four behaviours.** The normalizer's `combine` takes
two normal forms and returns the normal form of their composition. Its decision table is 3 x 3,
but it has only four outcomes — the left operand being an identity decides the result on its own
regardless of the right (three cells), and the right operand being an identity does the same
(two more). Five of the nine branches would be duplicates, and the three node kinds of a later
layer would make it sixteen cells for the same four outcomes.

The tempting collapse is a generic `operator()(const auto&, const auto&)` for the repeated
cases, which is the `default:` case of §3 wearing a template — the full combinatorial cost paid,
and the exhaustiveness it was paid for thrown away.

What fits is to dispatch on **one** operand, the one the recursion consumes, and to ask about the
other with `get_if`. That is not a relapse into the `if`/`else` chain this note argues against:
"is this operand an identity?" is a genuine one-off question in §3's sense, asked in isolation
and not as one arm of a dispatch, and a fourth node kind does not change its answer. One
exhaustive visit survives, over the operand whose kind actually selects the behaviour.

**Comparing two normal forms: the index check does the off-diagonal work.** Structural equality
looks like the honest nine-branch case — three diagonal branches doing real work and six saying
`false`. It is not, because `variant` already exposes the discriminator: compare
`lhs.alt.index()` to `rhs.alt.index()`, return `false` when they differ, and the six off-diagonal
branches are gone before any visit happens. What remains is a single visit over one side, using
`std::get` on the other, which the index check has just made safe. Three branches instead of
nine, still exhaustive, and a fourth node kind adds one branch rather than seven.

**The general rule, then.** Multi-visit earns its cost only when the behaviour genuinely varies
across the *grid* rather than along one axis or down the diagonal. Those two shapes cover most
real cases, and both reduce to a single visit. Reach for a second variant when you find yourself
writing nine genuinely different branches; until then it is a cost with no return.

---

## 5. Writing a visitor: the named struct

Rorke's precedent, from `src/ast/print.cpp`:

```cpp
struct ExprPrinter {
  std::ostream& out;      // context the branches need, as members
  int depth;

  void operator()(const MorphRef& e) const {
    out << indent(depth) << "ref " << e.name << ' ' << where(e.loc) << '\n';
  }

  void operator()(const IdMorph& e) const {
    out << indent(depth) << "id " << e.object.name << ' ' << where(e.object.loc) << '\n';
  }

  void operator()(const Compose& e) const {
    out << indent(depth) << "compose " << where(e.loc) << '\n';
    print_expr(*e.lhs, out, depth + 1);
    print_expr(*e.rhs, out, depth + 1);
  }
};
```

Called as `std::visit(ExprPrinter{out, depth}, expr.alt);`.

Four things that structure is doing:

- **Context as members.** A visitor's branches take exactly one argument — the alternative — so
  everything else arrives through the object. Construct it fresh at each call site with the
  context that call needs.
- **`const` on every branch.** The visitor is a temporary, usually built in the argument list.
  Marking the branches `const` keeps it from accumulating per-visit state, which would make the
  result depend on traversal order.
- **References as members, by design.** The visitor is created and destroyed within one
  expression, so it cannot outlive what it refers to.
- **Anonymous namespace.** It is an implementation detail of one `.cpp`, with no declaration in
  the header. Visitors are almost always file-local.

---

## 6. Writing a visitor: the `overloaded` lambda helper

The alternative, for when a named struct feels heavy:

```cpp
template <class... Ts>
struct overloaded : Ts... {
  using Ts::operator()...;
};
```

Three mechanisms stacked:

1. **`: Ts...`** — a lambda is a class with one `operator()`, so inheriting from N lambda types
   gives a type containing N call operators.
2. **`using Ts::operator()...;`** — the load-bearing line. Inheritance alone does **not** give
   an overload set: if name lookup finds `operator()` in two different bases, that is
   *ambiguous* and lookup stops there, never reaching overload resolution and never comparing
   parameter types. The pack expansion of using-declarations (C++17) hoists all of them into the
   derived class's own scope, where they are one set of names and ordinary overload resolution
   applies.
3. **Aggregate initialization** — `overloaded{f, g}` initializes each base from its lambda.
   Rorke builds with `-std=c++20`, where aggregate CTAD deduces `Ts...`. Most examples online
   carry a deduction guide (`template <class... Ts> overloaded(Ts...) -> overloaded<Ts...>;`)
   because C++17 required one. You can leave it out.

At the call site:

```cpp
std::visit(overloaded{
    [&](const ast::ObjectDecl& d)   { /* ... */ },
    [&](const ast::MorphismDecl& d) { /* ... */ },
}, d);
```

Exhaustiveness is unchanged — each lambda names a concrete type, so a missing branch is still a
compile error. The hazard is that `[&](auto& d)` is a one-word slip away and destroys it
(§4), whereas with a named struct you would have to go out of your way. Prefer the named struct
for a real pass; keep this for a two-line visit that would be silly to name.

---

## 7. Recursion: why `Compose` holds pointers

A variant alternative **cannot contain the variant by value**:

```cpp
struct Compose { MorphExpr lhs; MorphExpr rhs; };  // ill-formed: infinite size
```

`sizeof(MorphExpr)` would have to be at least twice `sizeof(MorphExpr)`. Indirection somewhere
is unavoidable, which is why `Compose` holds `std::unique_ptr<MorphExpr>` and why `MorphExpr` is
a forward-declarable wrapper struct rather than an alias (§2).

Because the children are the same type as the parent, the walk is recursive, and that creates a
small ordering puzzle `print.cpp` solves with a declaration:

```cpp
void print_expr(const MorphExpr& expr, std::ostream& out, int depth);  // declared

struct ExprPrinter { /* ... its Compose branch calls print_expr ... */ };

void print_expr(const MorphExpr& expr, std::ostream& out, int depth) { // defined
  std::visit(ExprPrinter{out, depth}, expr.alt);
}
```

The visitor calls the function and the function constructs the visitor, so one of them must be
declared ahead of its definition. Any recursive walk over `MorphExpr` will reproduce this shape:
**a free function that owns the `visit` call, and a visitor whose recursive branch calls back
into it.** Putting the `visit` directly in the branch would work too, but it duplicates the
`.alt` and the visitor construction at every recursion site.

Also note what the `Compose` branch does *not* do: it does not test whether `lhs` and `rhs` are
null. 0004 makes those pointers non-null by invariant — a `Compose` with a missing child is not
a representable tree — so a null check there would be guarding against a bug in the parser, not
against a legal input, and would quietly define behaviour for a state that should be impossible.

---

## 8. Visitors that need private access

A visitor in an anonymous namespace is a stranger to your classes. `ExprPrinter` doesn't care —
AST nodes are transparent structs. A visitor that needs to reach a class's **private** members
is a different situation, and this is the one that will come up in `sema`, where the branches
need the symbol table and the diagnostic list.

The cleanest route is a **nested class**, which since C++11 is a member of the enclosing class
and therefore has the same access rights as any other member — no `friend` needed:

```cpp
// in the header, private section:
struct SomeVisitor;            // declared, not defined

// in the .cpp:
struct Owner::SomeVisitor {
  Owner& self;
  void operator()(const ast::ObjectDecl& d) const { /* can touch self's privates */ }
  void operator()(const ast::MorphismDecl& d) const { /* ... */ }
};
```

Declaring it in the class but defining it in the source is what keeps the header from growing a
second type's worth of detail for something no caller can name.

The other route is **lambdas capturing `this`** inside a member function, which inherit that
function's access and so reach privates for free — at the cost of needing `overloaded` (§6) and
of putting both branch bodies inline in the middle of the function.

---

## 9. Edge cases and error messages

**`valueless_by_exception`.** The one way a variant can hold nothing: if assigning a new
alternative throws partway, the old value is already gone and the variant is left empty.
`std::visit` on such a variant throws `std::bad_variant_access`. Reaching this requires a
throwing move or copy constructor; Rorke's AST nodes hold `string_view`, `int` and `unique_ptr`,
none of which throw on move, so it cannot happen here. Know the name so the term isn't a mystery
if it ever appears in an error.

**Two alternatives of the same type.** `variant<int, int>` is legal but unvisitable by type —
`get<int>` and a single `operator()(int)` are both ambiguous. Not a risk for Rorke, where every
alternative is a distinct node type, but it explains why the library also offers index-based
`get<0>`.

**Reading the errors.** Variant diagnostics are long, and the useful line is rarely the first.

- *"no matching function for call to visit"* or a wall of `__invoke` candidates — usually a
  missing branch. Compare your `operator()` list against the alternatives in `ast.hpp`.
- *"no member named `alt`"*, or a complaint that your type is not a variant — the §2 asymmetry:
  a `.alt` on a `Decl`, or a missing one on a `MorphExpr`.
- *"`visit` requires the visitor to have the same return type for all alternatives"* — §4's
  return-type rule; one branch disagrees with the others.
- *"ambiguous"* at a call to `operator()` on an `overloaded` — the `using Ts::operator()...;`
  line is missing or misspelled (§6).

---

## 10. Checklist

Before committing a new visitor:

- [ ] One `operator()` per alternative, each naming a **concrete** type. No `auto&` branch.
- [ ] Identical bodies still written out separately, per `ast.hpp`.
- [ ] Branches `const`; no state accumulating in the visitor.
- [ ] `.alt` present for `MorphExpr` and `ir::Morph`, absent for `Decl`.
- [ ] All branches return the same type.
- [ ] Nested in the class if it needs private access; anonymous namespace otherwise.
- [ ] Recursive walks go through a free function that owns the `visit` call.
- [ ] One variant per visit, unless nine branches genuinely differ; see §4.

---

## Related

- `decisions/0004-morphism-expressions-are-a-closed-variant.md` — why the set is closed.
- `decisions/0005-name-uses-are-typed-by-namespace.md` — why `ObjectRef` and `MorphRef` are
  distinct types rather than one type with a namespace tag. The same instinct as 0004: put the
  distinction in the type system where the compiler can check it, not in a value.
- `src/ast/print.cpp` and `src/ir/print.cpp` — the two dump visitors, and the closest thing to a
  template for a new one. `src/ir/ir.cpp` has the two lowering visitors, and `src/sema/check.cpp`
  has the rest, nested inside `Checker` for the private-access reason in §8.
- `implementation-conventions.md`, *Switches over enumerations* — the `enum` analogue of this
  note's exhaustiveness argument, and the parallel is exact: `default:` is to a switch what
  `[](auto&)` is to a visit. Both make the compiler consider the set covered, and so both
  disable the one warning the arrangement existed to produce.
