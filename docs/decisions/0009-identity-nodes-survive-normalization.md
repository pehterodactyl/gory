# 0009 — Identity nodes survive normalization

**Status:** accepted, 2026-11-29
**Affects:** `docs/notes/L0-00-category.md` §6 and §7, `rorke/src/ir/ir.hpp`'s `Morph` and `Id`,
the unwritten normalizer and its `L0-CAT-IDL` / `L0-CAT-IDR` rewrites, `tests/ir/ids.gry`, and
§8's per-law test obligation

## Context

§7 moves the free-category result from being the *representation* to being **the invariant the
normalizer establishes**. The natural way to state that invariant — and the way §7 stated it
until this record — is:

> every layer-0 morphism has a normal form that is a chain of generator references containing no
> identity nodes

It reads well and it matches the mathematics it comes from: a morphism of a free category *is* a
path, and the identity *is* the empty path. It would also make the normalizer almost trivial —
flatten the tree, drop every `Id`, re-nest left — and would give the comparison in §6 a single
shape to compare.

It is false, and the counterexample is the shortest program that contains an identity.

## Decision

**A normal form is either a single `Id` node, or a left-nested chain of `Generator` nodes
containing no `Id` at all.** `\id_A` normalizes to itself.

`L0-CAT-IDL` and `L0-CAT-IDR` therefore delete an identity only where it has a composition
partner to be deleted *against*. An identity with no partner is already in normal form, and the
rewrites are conditional rules on `Compose` rather than a filter over nodes.

## Why

**Hom-sets are disjoint, and the chain-only form forgets which one.** `\id_A` lives in
`Hom(A, A)` and `\id_B` in `Hom(B, B)`, which §1 makes disjoint collections and
[0005](0005-name-uses-are-typed-by-namespace.md) makes distinguishable by object identity.
Neither expression contains a generator reference, so under the chain-only statement both
normalize to the empty chain, and §6's "equal exactly when their normal forms match" then
declares them **equal**. This is not an approximation that errs on one side: the two morphisms
are not even in the same hom-set, so the relation being decided would not be a coarsening of
equality, it would not be equality at all.

**The empty chain cannot be rescued by its context.** The obvious repair is to keep the empty
chain and recover the missing object from the enclosing declaration's signature, which is
available — [0003](0003-signatures-are-mandatory.md) guarantees every declared morphism has one.
It fails because normalization rewrites *subtrees*, not whole declarations. `\id_A \circ \id_A`
reduces to an empty subtree whose enclosing node is a `Compose`, and `ir.hpp` deliberately gives
`Compose` no endpoints to read. An empty chain is therefore a node whose meaning its own subtree
does not determine.

**And annotating the node is the cached signature §7 already rejected.** The second repair —
store the object on the chain node, so an empty chain knows which identity it is — is exactly
the design §7 turns down when it says a signature is derivable and deliberately not stored. Two
representations of the same fact, with every rewrite in §6 responsible for keeping them in step,
and the cache the only thing in the tree able to contradict the tree. This record and that one
hold each other up: given no cached endpoints, `Id` has to survive; given a surviving `Id`,
there is no reason to cache endpoints.

**Decidability survives either statement; soundness does not.** Worth separating, because §6's
claim is usually summarised as decidability. Both forms terminate and both give a total
comparison. The chain-only form decides the *wrong relation*. What §6 needs is not only that
equality is decidable but that the thing decided is equality of morphisms.

## What this does not decide

**How the normalizer represents a chain while it is working.** Nothing here forbids flattening a
composite into a `std::vector` during rewriting; the record constrains the normal *form* — a
property of the `Morph` the normalizer hands back — and not the algorithm that produces it.

**Whether `Id` survives at later layers.** Layer 1's `\langle f , g \rangle` branches, so
morphisms stop being paths and the free-category statement stops being the right invariant
altogether. That layer needs its own normal form, and this record will not constrain it.

**What equality does with two identities on the same object.** `\id_A` and `\id_A` are the same
morphism and compare equal; there is exactly one identity per object, so the question of
distinguishing two of them does not arise at layer 0.

## The cost, stated plainly

**The normal form has two shapes, so every consumer has two cases.** Comparing two normal forms,
printing one, matching one in a later rewrite — each must handle "a single `Id`" separately from
"a chain". The chain-only form would have collapsed all of that into one code path, and this is
the concrete price of the soundness argument above.

**The identity laws cannot be stated as "delete identities".** `L0-CAT-IDL` and `L0-CAT-IDR`
become conditional rewrites that have to see a `Compose` to fire, which makes them more
intricate than a filter and makes their tests two-part: an identity in a composition, which is
deleted, and an identity alone, which is not. §8's one-test-per-law obligation therefore does not
mean one *program* per law here.

**The statement is longer than the mathematics it encodes.** In the free category the identity
on `A` is the empty path at `A` — one notion, no special case. The two-shape normal form is an
artifact of representing paths as trees that carry no endpoint annotation. A reader who knows the
category theory will find the extra case inelegant, and they are right: it is bookkeeping forced
by the representation, not content.

## Rejected alternatives

**The empty chain, with the object read from the enclosing signature.** Rejected above: a rewrite
can produce an empty subtree, and the enclosing `Compose` has no signature to read.

**The empty chain, with the object stored on the chain node.** Collapses into the cached-signature
design §7 rejects, and would make this record's problem reappear as a synchronisation problem.

**Keep the chain-only form, and guard the comparison with a signature check.** Compare normal
forms only after confirming the two declarations' signatures agree, which does rule out
`\id_A = \id_B`. Rejected because it leaves a representation in which **a node does not determine
its own meaning** — an empty chain denotes a different morphism depending on where it sits — and
pushes the repair out into every call site that compares anything. The first casualty is
observability: `tests/ir/ids.gry` currently pins `morphism i : A \to A = \id_{A};` to the line
`id A`, and under this alternative every identity in the language would print as the same absence
of a line, so the dump would stop distinguishing morphisms that differ.

**Normalize `\id_A` to a distinguished per-object node.** This is what `Id` is. The alternative is
a renaming, recorded only so that a later reader does not mistake it for an unexplored option.
