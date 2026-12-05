# 0008 — Definitional cycles are rejected

**Status:** accepted, 2026-11-24
**Affects:** `src/sema/check.cpp`'s third pass, `src/sema/check.hpp`'s contract, `tests/sema`,
`docs/notes/L0-00-category.md` §4, and the still-open recursion policy

## Context

[0006](0006-declaration-order-carries-no-meaning.md) closes by naming this obligation and
declining it:

> Order-free resolution makes this writable:
>
> ```
> morphism f : A \to A = g ;
> morphism g : A \to A = f ;
> ```
>
> Both names resolve. Both signatures check. Nothing in §5's three rules is violated — the program
> is well-typed and means nothing, because neither definition bottoms out.

That is the whole problem, and note what it is *not*. It is not a name error: resolution succeeds,
twice. It is not a type error: both signatures are `A \to A`, and composition's domain condition is
satisfied wherever these names appear. Every check the compiler had before this record passes, and
the program still fails to denote anything — ask what morphism `f` *is* and the only available
answer is "whatever `g` is", which is "whatever `f` is".

The mathematics is unambiguous about what has gone wrong. A morphism in a category is an element
of a hom-set, and `Hom(A, A)` is a collection fixed in advance by the signature; a declaration with
a body is a *claim* that a particular element of that collection is the one named. `f = g, g = f`
makes no such claim. It is two equations with every element of `Hom(A, A)` as a solution when
`Hom(A, A)` is a singleton, and with none distinguished otherwise — which is a different situation
from `f`'s value being unknown. There is nothing to be unknown.

0006 also records that this cannot be fixed where it was created. Requiring declaration-before-use
would make cycles unwritable, and that alternative was rejected there for reasons of its own, with
the loss handed here:

> Note what is lost with it — the explicit, visible block on cycles — which is precisely the
> obligation handed to the record on definitional cycles.

## Decision

**A morphism definition may not depend on itself, directly or through any chain of other
morphisms.** A program containing such a cycle is rejected with a `Severity::Error` diagnostic.

The check is a third semantic pass, after collection and resolution, over a graph that is **not**
the AST:

- **Nodes** are morphism declarations.
- **Edges** go from a declaration to each morphism its body *names*, followed through the symbol
  table. One `MorphExpr` can never contain a cycle — it is a finite tree the parser built — so no
  amount of care in pass 2 could have found this.
- **Leaves**, equivalently nodes with no outgoing edges, are of exactly three kinds: a generator,
  which by [0003](0003-signatures-are-mandatory.md) has no body and so no references; an `\id_A`,
  whose one name is an *object* and so contributes nothing to this graph; and a reference that
  failed to resolve, which pass 2 has already reported.

Detection is a depth-first search with the standard three states — unvisited, on the current path,
finished — entered from every declaration in source order. Reaching a node that is on the current
path is the cycle; reaching a finished node stops immediately, which is what keeps the pass linear
in the size of the program rather than exponential in the depth of the composition chains.

Four further commitments, each of which is observable and therefore frozen in a golden file:

**A cycle is reported once, at the first declaration of the loop in source order**, with notes
tracing every edge. `tests/sema/trio.err` is the three-morphism case.

**The reaching prefix is trimmed.** A declaration that merely *reaches* a cycle is not part of one
and is not named. `tests/sema/reaches.err` is the test: `f → g → h → g` reports `g` and `h`, and
says nothing about `f`.

**An unresolved reference is a leaf, not an abort.** The pass runs even when resolution found
errors, so one compile reports an undeclared name *and* a cycle elsewhere in the same file.

**Diagnostics are grouped by pass, not sorted by location.** All redeclarations precede all
undeclared names, which precede all cycles, so a cycle on line 2 is reported after a typo on line
9. `tests/sema/passorder.err` fixes this. It cannot be repaired by sorting afterwards: a `Note`
belongs to whichever diagnostic precedes it and nothing in `Diagnostic` records which, so a sort
would have to move error-plus-note groups as units and has no way to identify them.

## Why

**It is what makes every layer-0 program terminate.** This is the real content of the decision.
Without recursion there is no construct in the language whose meaning requires a fixed point, and
with cycles rejected there is no way to write one by accident. A `.gry` file at layer 0 therefore
describes a finite category and nothing more — it is not Turing complete, deliberately, and this
pass is the single place that fact is enforced rather than hoped for.

**The alternative is nontermination, not a diagnostic.** Accepting the cycle defers the problem to
whatever first tries to find out what `f` is. At that point the failure is a hang or a stack
overflow in a component that no longer has a `SourceLocation` to report, so the error becomes
unattributable exactly when the user most needs it attributed. Rejecting at check time is what
keeps this a message with a line number on it.

**Rejecting now and permitting later is additive.** 0006 already made this argument and it is worth
restating because it is the reason this record can be written before the mathematics of recursion
is settled: programs that are errors today become legal, and no program that compiles today changes
meaning. In [0001](0001-no-grouping-form-at-layer-0.md)'s sense this is the safe direction, and it
is the only reason it is safe to decide this now.

**A cycle is cheap and local to detect.** Linear in declarations and references, with no fixed-point
iteration and no analysis that could be approximate. The check is exact: it reports a cycle if and
only if one exists. Very few semantic properties are like this, and it would be a poor trade to
defer an exact, linear check to a later phase where it would be neither.

**The trace is what makes the error actionable.** Naming only the declaration would tell a
programmer that something is circular without saying through what. Four morphisms in a loop is
already past the point where the chain can be reconstructed by eye, and the notes are the whole
difference between a diagnostic and a puzzle.

## What this does not decide

**Whether recursion is ever admitted, and with what semantics.** That is the open policy this
record is careful not to pre-empt. If recursion arrives, this pass does not disappear: it becomes
the thing that *identifies* recursive definitions, which something downstream then has to give
meaning — a least fixed point, a corecursive reading, or an explicit `\mu`-style binder that makes
the recursion syntactically visible. All of those need a domain-theoretic story that the notes do
not yet have, and none of them is blocked by this record.

**Self-referential objects.** Not a question at layer 0: an object declaration has no body and so
no outgoing edges at all. A later layer with object-level definitions would need its own graph and
its own version of this record.

## The cost, stated plainly

**Mutual recursion is unwritable, and it is the thing most likely to be wanted.** Not an obscure
corner — the pair in 0006's example is the first program anyone writes when testing what the
language permits. The rejection is correct for layer 0 and will look arbitrary to anyone who
arrives expecting a programming language rather than a description of a category.

**Overlapping cycles can report once.** The unit of reporting is not the cycle but the *back edge*
— the one reference whose target was still on the current path when it was read. Because a finished
node is never re-entered, every edge in the program is examined exactly once, so the number of
cycle diagnostics equals the number of back edges found, and a single back edge may lie on many
distinct loops. Two cycles therefore collapse into one diagnostic exactly when they share their
back edge, which is narrower than sharing *an* edge. `tests/sema/overlap.err` is the case:

```
morphism f : A \to A = g \circ h ;
morphism g : A \to A = k ;
morphism h : A \to A = k ;
morphism k : A \to A = f ;
```

`f → g → k → f` and `f → h → k → f` share the back edge `k → f`, and only the first is reported —
`h` is walked, reaches `k`, finds it finished, and stops. Fixing the reported loop reveals the
second on the next compile. Two cycles sharing a *forward* edge both report, since each has its own
back edge; `tests/sema/twocycles.err` shows the disjoint case doing the same. This is a deliberate
trade for the linearity and for not reporting the same loop from every entry point into it.

**The same declaration can carry two cycle errors.** A consequence of the above that is worth
seeing written down, because it looks like a duplicate: when two loops through one morphism have
distinct back edges, that morphism's name appears twice with the identical error text and a
different note trace under each. The traces are what differ and what the reader needs. No decision
has been taken about whether to merge such a group under one error line.

**A long cycle produces a long diagnostic.** Ten morphisms in a loop is one error and ten notes:
`tests/sema/longcycle.err` is exactly that, and its eleven lines are the frozen record that the
trace grows with the loop. There is no elision, and no decision has been taken about what to do
when the trace is longer than a screen.

**A redeclared morphism appears in the graph as a node nothing can point at.** The walk enters from
every declaration in `program.decls`, while every edge lands on a table entry — and after a
redeclaration those are not the same object. The extra node is harmless, because any cycle
reachable from it is a cycle among table entries and so reachable from one of them too, but it
means the pass visits declarations the table does not hold. Noted because it looks like a bug when
first encountered.

**Diagnostic order is no longer source order.** Stated above as a commitment; it is also a cost.
The first thing a reader of `.err` expects is top-to-bottom, and this suite does not provide it.

## Rejected alternatives

**Permit cycles, and fail at evaluation.** The natural position if the compiler is read as a
pipeline that should only reject what it provably must. Rejected because nothing evaluates yet, so
the rejection would be deferred to code that does not exist, and because — per *Why* above — the
failure at that point is a hang without a location rather than a diagnostic with one. Revisit only
together with a recursion policy that gives cyclic definitions a meaning.

**Give cycles a fixpoint semantics.** Treat `f = g, g = f` as a corecursive definition and solve
it. This is the mathematically interesting answer and it is genuinely available — but it requires
choosing *which* solution, which means ordering the hom-sets and arguing for least fixed points, and
none of that exists in `L0-00`. Rejected as premature rather than wrong, and explicitly left open
above.

**Require declaration-before-use, making cycles unwritable.** Rejected in
[0006](0006-declaration-order-carries-no-meaning.md), not here, and on grounds that have nothing to
do with cycles: it gives declaration order a meaning the mathematics does not have. Worth recording
again because it is the cheapest possible implementation of this record — zero code — and because
0006 names its rejection as the reason this record has to exist at all.

**Detect cycles during resolution.** Folding pass 3 into pass 2 looks like it would save a
traversal. It would not work: pass 2 walks each body's tree in isolation, while a cycle is a
property of the graph *between* bodies, and an edge may point at a morphism declared later in the
file — whose body pass 2 has not read yet. The two passes answer questions of different shapes over
different structures, and the only thing they share is the table.

**Warn rather than error.** Rejected because the compiler would then be accepting a program it
cannot explain. A warning says "this is probably not what you meant"; the right statement here is
that the program does not denote anything, which is an error by construction.
