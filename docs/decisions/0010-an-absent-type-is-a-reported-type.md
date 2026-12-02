# 0010 — An absent type is a reported type

**Status:** accepted, 2026-11-29
**Affects:** `rorke/src/sema/check.cpp`'s fourth pass, `rorke/src/sema/check.hpp`'s contract,
`docs/spec/judgments.md`'s *Presuppositions*, and
`tests/sema/{mismatch,idmismatch,suppress,sigjoin,cycletype}`

## Context

Pass 4 derives a signature for every morphism body and compares it against what the declaration
claims. Its walk differs in kind from the three before it: passes 1 to 3 establish *local* facts
about one piece of syntax, while this one is **recursive over an expression**, and that changes
what a single failure means.

A redeclaration is a fact about one name. An undeclared name is a fact about one reference. But
an ill-typed composition invalidates the type of everything above it — in
`tests/sema/suppress.gry`,

```
morphism m : A \to D = k \circ g \circ f ;
```

the inner join `k \circ g` does not meet, so the inner node has no signature, the outer
composition has no signature either, and there is consequently nothing to compare against `m`'s
declaration. Three places where the pass can see that something is wrong, and one mistake.

The implementation forces the question rather than leaving it implicit: `type_of` returns
`std::optional<Signature>`, so every caller has to decide what an empty one means.

## Decision

Two commitments, both observable and therefore frozen in golden files.

**An absent signature means "a diagnostic has already been issued for this subtree."** It never
means "unknown", and never means "look again". A caller handed `nullopt` reports nothing and
returns `nullopt` in turn, so suppression propagates upward to the declaration comparison and
stops there. `tests/sema/suppress.err` holds the single diagnostic that program produces.

**A signature mismatch is one diagnostic, at the declaration, naming both signatures in full.**
Not one per end that disagrees, and not anchored at whichever end disagrees:

```
mismatch.gry:5:10: error: morphism 'g' is declared 'A \to C' but its body is 'A \to B'
```

`tests/sema/mismatch.gry` covers all three cases — domain only, codomain only, both — and each
is one line.

**Suppression is confined to a single expression.** Across declarations it is not merely avoided
but impossible, which is [0003](0003-signatures-are-mandatory.md)'s doing: a reference's type is
read from its referent's *declaration*, never from its body, so pass 4's declaration graph has no
edges at all and no ill-typed body can silence another. `tests/sema/sigjoin.err` is the
observable form — an undeclared object in the signature *and* a bad join in the body, reported
independently, two diagnostics from one declaration.

## Why

**The alternative is a cascade, and a cascade trains users to ignore the tail.** Reporting at
every node that cannot derive a signature turns one mistake into a diagnostic per enclosing
operator, growing with nesting depth. The first message is the only one with information in it
and every later one is a restatement from further away, so the user learns to read the first line
and recompile — which is the behaviour that makes a diagnostic suite worthless.

**`std::optional` forces the decision on the caller; a sentinel does not.** The usual
implementation of this idea is an error *type* — Clang's `ErrorType` — which flows through the
checker like any other and is tested for by whoever remembers to. An `optional` return cannot be
used without being unwrapped, so every site that consumes a derived signature has to state what
it does when there is none. That is the whole reason the poison value is an empty optional rather
than a `Signature` with null members: the invariant on `Signature` (both pointers non-null, or no
`Signature` at all) exists so that nothing downstream has to guard a dereference.

**One diagnostic per mismatch, because a mismatch is one claim.** A declared signature is a claim
about an ordered *pair*, and `A \to C` against `A \to B` is one claim that failed, not a domain
fact plus a codomain fact. Anchoring the error at the disagreeing end was tried and reverted
during implementation: pointing at `C` implies that `C` is individually at fault, when the
program is equally repairable by changing the body, and in the both-ends case there is no single
end to point at. Showing both signatures at the declaration states what was claimed and what was
found and lets the reader decide which is wrong.

**The spec already says what; this says why.** `judgments.md`'s *Presuppositions* section states
normatively that the two `declared` premises are discharged by resolution, so the absence of a
derivation means a diagnostic was already issued. That is the rule. This record is why the rule
is that and not something else, which is the division of labour the docs already use — the notes
reason, the records decide, the specs state.

## What this does not decide

**Whether notes may be attached to a suppressed subtree.** Nothing above forbids a future
`Severity::Note` pointing at the inner failure from the outer one. It is not done today because
there is nothing to say that the single error does not already say, and because
`diagnostic.hpp` makes a note belong to whichever diagnostic precedes it, so adding one is a
commitment about ordering as well as content.

**What inference would do here.** 0003 makes pass 4 a *checker*, so a body never has to be
consulted to discover a type. If some later layer ever infers, `nullopt` acquires a second
possible reading — "not yet determined" — and the two must be distinguished by something other
than an empty optional. This record would need revisiting, not extending.

## The cost, stated plainly

**A real second mistake in the same expression can be hidden.** If the outer composition would
*also* have failed for an independent reason, that failure is never reported, because its operand
has no signature to fail against. The suppression is bounded, though, and worth stating
precisely: only the enclosing chain is silenced, never a sibling. `(a \circ b) \circ (c \circ d)`
with both inner joins bad reports both, because the `Compose` branch derives both operands before
testing either — a deliberate ordering, and the reason it is written that way rather than
returning early on the left.

**The mismatch message does not say which end differs.** The reader compares two pairs by eye.
For `A \to C` against `A \to B` that is instant; for longer object names it is not, and no
golden file would catch the day it becomes a nuisance.

**Silence is untestable from the outside.** A suppressed subtree and a subtree that was never
visited produce identical output: nothing. The only defence is a case whose golden asserts an
*exact* diagnostic count, which is what `suppress.gry` and `sigjoin.gry` are for — the first
pins one diagnostic where a cascade would give three, the second pins two where cross-suppression
would give one. Neither is interesting to read, and both are load-bearing.

**`tests/sema/cycletype.gry` passes pass 4 in silence, which looks wrong.** `morphism f : A \to B
= f;` is reported as a cycle and produces no type error, because the reference's type is read off
`f`'s own declaration and matches it. That is correct and it is the point of the no-edges
argument above, but a reader expecting a program with one bad declaration to produce one
diagnostic per pass will read the golden as a missing check.

## Rejected alternatives

**A sentinel error signature.** Covered under *Why*: it makes handling optional in the English
sense, which is the failure mode an optional in the C++ sense prevents.

**Report at both ends of a mismatch, or at the end that disagrees.** Tried and reverted. It
splits one claim into two diagnostics, and it has no answer for the case where both ends differ.

**Abort the declaration at its first type error.** Rejected because it contradicts the
`NOTHING SHORT-CIRCUITS` contract in `check.hpp`, for the reason given there: one compile should
report every independent problem. Suppression within an expression is not short-circuiting —
the subtree with the mistake *was* reported — and the distinction is the whole content of this
record.

**Continue with a best-effort signature taken from the declaration.** When a body fails to type,
use the declared signature as its type and keep checking. Rejected because it invents a
derivation the rules do not produce: `judgments.md` records that the rules form a function rather
than a search, and a fabricated premise would let the pass report a *consequence* of a signature
no rule ever derived.
