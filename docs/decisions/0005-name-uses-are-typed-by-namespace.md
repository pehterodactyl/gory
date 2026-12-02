# 0005 — Name uses are typed by namespace

**Status:** accepted, 2026-11-04
**Affects:** `src/ast/ast.hpp`, the parser's declaration builders, name resolution, the type
checker, and the node-per-production rule recorded in
[0004](0004-morphism-expressions-are-a-closed-variant.md)

## Context

`docs/spec/grammar.md` has one production for names:

```ebnf
name = ? identifier token ? ;
```

One production, because the grammar genuinely cannot tell the two namespaces apart. `A` and `f`
are the same terminal, and whether an occurrence denotes an object or a morphism is fixed
entirely by the **position** it appears in — after `object`, or between `:` and `\to`, or inside
`\id_{...}` — never by its spelling. There is no syntactic category of "object name" to make a
production out of.

That was unproblematic while every node held exactly one name. `ObjectDecl` is a view and a span;
so is `MorphRef`. `MorphismDecl` is the first node that breaks it: it holds **three** names from
**two** namespaces — a morphism being declared, and two objects bounding its signature — and each
of the three can fail resolution independently. `morphism f : A \to B ;` with `B` undeclared must
underline `B`. A single `loc` per node, which is what every earlier node has, cannot express that.

So the node needed either three spans laid out flat beside three views, or a type pairing each
view with its own span.

## Decision

**An object name used where a declared object is expected is an `ast::ObjectRef`** — a
`string_view` and a `SourceLocation`. `MorphismDecl` holds two of them for its signature, and
`IdMorph` holds one for its subscript and drops its own `loc` entirely.

**A name being defined stays a plain `string_view`.** `ObjectDecl::name` and
`MorphismDecl::name` are not reference types.

This makes the node set sort into four kinds, which is a more useful division than the production
each node came from:

| Kind | Nodes | What they do with a name |
|---|---|---|
| definitions | `ObjectDecl`, `MorphismDecl` | introduce it |
| references | `ObjectRef`, `MorphRef` | use one introduced elsewhere |
| constructors | `IdMorph` | use none — build a morphism from an object |
| composites | `Compose`, `MorphExpr` | combine the above |

There are exactly **two** reference kinds because layer 0 has exactly two namespaces.

## Why

**The type is the only place the namespace can live.** A `string_view` into the source carries no
evidence of which table resolves it. If object uses and morphism uses share a representation, then
handing one to the wrong resolver is a well-typed program: the object resolver accepts a morphism
name and reports *no such object f* about a morphism that exists and is in scope. That is the
worst shape a diagnostic can take — confidently wrong about a program that may be fine. Distinct
types make it a compile error in Rorke instead, and `MorphismDecl` is precisely where the mistake
becomes available, because it is the first node holding both kinds at once.

**A pair cannot drift out of correspondence.** The alternative was six flat fields in
`MorphismDecl`: three views and three spans, related only by their declarations being adjacent.
Nothing connects `dom` to the span meant for `dom`; a builder that fills one and forgets the other
compiles, and the error surfaces as a diagnostic underlining the wrong text. Bundling removes the
correspondence rather than documenting it.

**Every occurrence gets its own span, not every name.** `morphism f : A \to A ;` mentions `A`
twice and produces two `ObjectRef`s with two spans. This is what lets a diagnostic point at the
mention that is wrong rather than at the first one, and it is why the span belongs to the *use*
and not to some shared record of the name.

**Definitions are not references, and typing them alike would invert a direction.** A definition's
name is the key that goes **into** a table; a reference's is a query that comes **out**. Giving
`ObjectDecl::name` the same type as an object use would let a declaration be passed to the code
that looks names up, which is not a subtle error but a backwards one. The asymmetry in the node
set is real and worth preserving in the types.

## `IdMorph` is a constructor, not a reference

`\id_{A}` names nothing. No table has an entry for it, no program declares it, and §5's identity
rule produces its signature `A \to A` out of the object alone. So it is **not** a kind of
`MorphRef`, and it is not a declaration either — it is an alternative of `atomic morphism` and
appears only inside a body, to the right of an `=`.

What it *does* contain is an object use, with all three of the properties above: resolvable,
independently failable, and the thing a diagnostic underlines. So the node keeps its own identity
in the variant and its single field is an `ObjectRef`. It is the one node with no `loc`, because
its only span is the one inside that child, and 0004 forbids duplicating a child's location.

Layer 1's product projections will be constructors too. They join this category rather than the
references.

## Consequence for 0004

0004 opens from "one node type per production" and tabulates each node against the production it
came from. `ObjectRef` has no row to sit in: **no production asks for it.** That rule is hereby
qualified rather than overturned — productions still determine where nodes are *needed*, and the
two departures 0004 already records (that `name` yields no node, and that `atomic morphism` yields
two) are both about counting nodes per production. This is a third departure of a different kind:
a node that exists to carry a distinction the grammar is structurally unable to draw.

The test for adding another such node is narrow. It must record something fixed by position rather
than by spelling, that a later phase would otherwise have to rediscover, and that has a wrong
answer a plain view would let through silently. Convenience is not on that list.

## The cost, stated plainly

**One more type than the grammar justifies.** A reader comparing `ast.hpp` against
`spec/grammar.md` finds a node with no counterpart, and the justification is a property of the
*resolver*, not of the syntax. That is a real asymmetry between the two documents and the header
comment has to carry the explanation.

**Two types with identical layout that must never be unified.** `ObjectRef` and `MorphRef` are a
view and a span apiece. Every future reader will see the duplication and want to factor it out,
and doing so destroys the entire benefit. There is no mechanism preventing it — only this record
and the comment above the expression section.

**A node that breaks the span invariant.** `IdMorph` has no `loc`, so "every node carries a span"
is no longer true of the tree; the rule is now about names rather than nodes. Any code that
assumed it could ask an arbitrary node for its location needs a visit instead.

**It will grow once per namespace.** Layer 5's natural transformations introduce a third kind of
nameable thing, whose components are written `\eta_A` — a *morphism*-valued form containing an
**object** use, so `ObjectRef` is reused there while the transformation's own name needs a fourth
reference type. One new type per namespace, each one a view and a span, each one unfactorable.

## Rejected alternatives

**Three views and three spans, flat in `MorphismDecl`.** Nothing else in the tree would have
moved, and `ObjectRef` would not exist. Rejected because the view–span correspondence becomes a
convention held up by field naming, and because the namespace distinction stays unrepresented —
both failures being silent ones.

**A shared `Named` struct for every name in the tree.** The maximal factoring: one type, a view
and a span, used by all five name positions. Rejected for the reason this record exists — it makes
an object use, a morphism use and a declaration interchangeable at every call site, which is
exactly the set of confusions the types are here to prevent. This was rejected twice before
`ObjectRef` was proposed, and `ObjectRef` is not a retreat toward it: it is one type per
namespace, with definitions deliberately left out.
