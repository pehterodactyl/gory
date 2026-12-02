# 0002 — Composition nests left; associativity stays a theorem

**Status:** accepted, 2026-10-25
**Affects:** `docs/notes/L0-00-category.md` §4 and §7, the parser's composition loop, the
normalizer's canonical form

## Context

`\circ` is the only infix operator at layer 0, so precedence does not arise — only associativity
does. §6's `L0-CAT-ASSOC` makes both parse trees of `f \circ g \circ h` denote the same
morphism, so the parser's choice of nesting direction is **semantically free**. It still has to
be made, because the parser must emit *some* tree, and §7 needs a canonical shape for normal
forms to be comparable.

Two questions were settled together, because they are the same question seen from the grammar
side and the IR side.

## Decision

**Composition parses left-associatively**, and the IR's composition node stays **binary**.
`f \circ g \circ h` becomes `(f \circ g) \circ h`, and left-nested is the canonical shape a
normal form takes.

Left rather than right for one practical reason: left-associative recursive descent is an
iterative loop — parse an atom, then while the next token is `\circ`, consume it, parse another
atom, and fold it into the accumulated left-hand side. Constant stack depth, and it terminates
on any token that is not `\circ`, which keeps the production LL(1). Right-associative parsing is
equally short to write but recurses once per operator. (Note that the functional-language
convention runs the other way — Haskell's `.` is `infixr` — so this is a deliberate divergence
from the habit a reader may bring, not an oversight.)

## Rejected alternative: the n-ary node

Composition could have been a node holding a **list** of morphisms rather than two children.
Associativity says the only information in a composition chain *is* the sequence, so a flat list
represents exactly that, with real benefits: `L0-CAT-ASSOC` would hold by construction, the
normalizer would not need an associativity rewrite at all, and comparing two composites would be
a list comparison rather than a search over re-associations.

It was rejected on math-first grounds. **A law that holds by representation cannot be tested.**
§8's obligation is one test per law ID, and under an n-ary node `L0-CAT-ASSOC` would have no
test content — there would exist no program in which associativity could fail, so there would be
nothing to assert. The law would have become a fact about a data structure rather than a
checkable statement about the semantics.

Keeping the node binary keeps associativity a **theorem the implementation satisfies**, provable
by a test that composes three morphisms two ways and compares normal forms.

## The cost, stated plainly

§7 already records the general form of this cost: with a tree rather than a sequence, all three
layer-0 laws must be implemented as actual rewrites. This decision adds the specific part —
`L0-CAT-ASSOC` must be a real re-association pass over a binary tree, which is the most
intricate of the three rewrites and the only one that can loop if written carelessly, since
re-association can be applied in both directions forever. The canonical direction fixed above is
what terminates it: rewriting proceeds only toward left-nesting.

This is a cost accepted **in exchange for the law being testable**, which is the whole point.
