# 0004 — Morphism expressions are a closed variant

**Status:** accepted, 2026-11-02
**Affects:** `docs/notes/L0-00-category.md` §5 and §7, `docs/spec/grammar.md`, `src/ast/`, the
parser's expression builder, the type checker, the normalizer

## Context

`docs/spec/grammar.md` gives layer 0 two expression productions, `morphism expression` and
`atomic morphism`, and the AST was settled as **one node type per production** so that a node's
C++ type *is* its tag and no node carries a kind field. `atomic morphism` has two alternatives,
a name and `\id_{A}`, and those were **split into two node types** rather than one node with a
discriminator — §5 enumerates three typing rules (signature lookup, identity, composition), each
rule applies to exactly one of the three shapes, and nothing is checked by two of them. Three
rules, three node types:

| Node | Production / alternative | §5 rule |
|---|---|---|
| `MorphRef` | `atomic morphism`, the name alternative | signature lookup |
| `IdMorph` | `atomic morphism`, the `\id` alternative | identity |
| `Compose` | `morphism expression` | composition |

`Compose` is the first node with children, and a child may be any of the three. That forces a
single question the rest of the node set inherits: how a node holds "one of these" without
knowing which.

## Decision

A morphism expression is a **closed `std::variant`** over the three node types. Dispatch is
`std::visit`; there is no base class, no virtual function and no kind tag anywhere in the AST.

Each later layer **adds an arm** to that variant along with its node type.

### Exhaustiveness is the point

The property being bought is that the set of expression shapes is known to the compiler. When
layer 1 adds a node for products, every `std::visit` in the codebase that does not yet handle it
**fails to compile**. The list of places that must learn about a new construct is produced by
the build rather than by memory, which is the same discipline `TokenKind` already enforces at
the lexical level.

**This guarantee is forfeited by a generic branch.** An `[](auto&)` arm in a visitor matches
every future alternative, so the visit keeps compiling and silently does the wrong thing with a
node it has never seen. A generic arm is therefore not a style preference here — it disables the
only reason the variant was chosen over a base class. Visitors spell out one branch per
alternative, even where two branches have identical bodies.

### Why editing the variant per layer is not a layer violation

The concern that motivated the alternative was that **a layer should not force edits to the
layers beneath it**. The variant does not breach that, for two reasons already settled
elsewhere.

First, `token.hpp` makes the same commitment one level down, explicitly: the token set is layer 0
only, with `Comma`, `Plus`, `Caret` and the rest recorded as deliberate absences that arrive
"with the construct that needs it," so that the enum stays an honest reflection of what the
language can currently say. Layer 1 must already extend `TokenKind`, the lexer's tables, the
grammar, the typing rules and the normalizer. Extending one more declaration is the same kind of
act, not a new kind.

Second, `decisions/0001` already fixed the standard for *additive*: adding a grouping form later
counts as additive even though it edits the grammar and gives `atomic morphism` a new
alternative, because **nothing existing changes** — no production is rewritten and no program
that parsed before parses differently. A new variant arm meets that standard exactly: no
existing alternative changes, and no layer-0 tree changes shape.

What the concern is really protecting is that **adding a layer must not change the meaning of a
layer-0 program.** That is a conservativity property about semantics, checked by the golden
tests in `rorke/tests/`, and it is independent of whether the node set is open or closed.

## Rejected alternative: the virtual base class

`MorphExpr` as an abstract base with the three nodes deriving from it and children held as
`std::unique_ptr<MorphExpr>`. This is the conventional shape, and it is genuinely open — layer 1
adds a node and edits nothing that exists.

It was rejected because **that openness points the wrong way.** A new derived node leaves the
checker, the normalizer and the printer compiling while silently mishandling it: the walkers
either end a `dynamic_cast` chain in a default case or fall through a visitor's catch-all, so the
failure surfaces as a wrong answer on a layer-1 program rather than as a build error. The work of
teaching every walker about the new node is not removed by extensibility — only the reminder is.
Recovering the concrete type also costs either a visitor built by hand or the kind tag that
node-per-production exists to avoid.

## Mechanics this commits to

The type is recursive, so laying out the variant requires `Compose`'s size, which requires the
variant's. A pointer breaks the cycle, and the indirection goes **inside `Compose`** with the
variant wrapped in a struct:

```cpp
struct MorphExpr;                                      // deliberately incomplete here

struct Compose {
  std::unique_ptr<MorphExpr> lhs, rhs;
  SourceLocation loc;                                  // the `\circ` itself
};

struct MorphExpr { std::variant<MorphRef, IdMorph, Compose> alt; };
```

`unique_ptr` to an incomplete type is legal, so `Compose`'s size is fixed — two pointers and a
`SourceLocation` — whatever `MorphExpr` turns out to be. This avoids a hand-rolled copyable box, which is the only other way to
place a recursive arm in a variant.

`Compose` holds `lhs` and `rhs` as positions in the source text, not as order of application.
`f \circ g` applies `g` first, as `token.hpp` records for `Circ`, so no field here may be named
`first` or `second`.

### Every node stores the span of the token that is uniquely its own

`Compose`'s `loc` is the `\circ` operator's span, and that generalises to an invariant over the
three expression nodes and `ObjectDecl`. The declaration nodes this record does not reach -
`MorphismDecl` and whatever node `program` gets - are expected to follow the same rule, but their
rows belong in the record that designs them:

| Node | `loc` is the span of |
|---|---|
| `ObjectDecl` | the declared name |
| `MorphRef` | the referenced name |
| `IdMorph` | the subscript's object |
| `Compose` | the `\circ` |

Two properties make this the right rule rather than an arbitrary one. Each of those spans is
**what that node's own diagnostics underline** — a redeclaration points at the name, a
composition mismatch at the join that fails to typecheck, since neither operand of a bad
`\circ` is wrong by itself. And each is **unreachable from anywhere else in the tree**: a
child's span is behind a `std::visit` and a recursion when that child is itself a `Compose`, and
a span covering a whole construct is not even representable, because `SourceLocation` is a run
within one line while a declaration may wrap.

The invariant is therefore also a prohibition: no node synthesises a span by spanning its
children, and no node stores a location that one of its children already holds.

## The cost, stated plainly

- **The tree is move-only.** `unique_ptr` members make `MorphExpr` non-copyable, so a subtree can
  be moved but not duplicated. This is the one cost to re-examine when §7's normalizer is
  written: a rewrite that wants to duplicate a subtree must either clone explicitly or
  restructure to move. `L0-CAT-ASSOC` re-associates rather than duplicates, so layer 0 does not
  need it.
- **One central declaration grows per layer**, and it is a place two layers can collide in a diff.
- **`std::visit`'s errors are bad.** A missing branch reports as a failure to find a common return
  type across the overload set, typically naming the whole variant. The error is reliable; its
  text is not.
