# 0006 — Declaration order carries no meaning

**Status:** accepted, 2026-11-07
**Affects:** `docs/notes/L0-00-category.md` §5, `docs/spec/grammar.md`'s "does not say" table,
name resolution, `src/ast/ast.hpp`'s `Program`

## Context

`Program` holds its declarations in a `std::vector`, in the order they were written. That raised a
question the grammar does not answer and the AST cannot: does a name have to be declared **above**
the place it is used?

```
morphism f : A \to B ;
object A ;
object B ;
```

`spec/grammar.md` already assigns "whether a name was declared before use" to the type checker,
which settles *where* the question is answered without settling *what the answer is*. A resolver
that walks the declarations once and looks each name up as it goes rejects the file above; one that
collects every declared name first and resolves afterwards accepts it. Both are ordinary
implementations, and the choice between them is a language rule, not an implementation detail.

Three positions were live. A single pass, under which every use must follow its declaration. Two
passes with **morphism** references restricted to names already seen, which makes object order
irrelevant while keeping morphism order significant. And two passes throughout, under which order
is irrelevant for both.

## Decision

**Declaration order has no semantic significance.** Resolution collects every declared name in the
program before resolving any reference, so a signature may name an object declared further down the
file and a body may name a morphism declared further down the file.

Order is **preserved** in `Program::decls`, but only so that diagnostics are reported in source
order. Nothing about resolution or typing consults it.

## Why

**Objects and morphisms must be treated alike, and this is a place where a rule could silently
stop treating them alike.** The restriction-on-morphisms-only position was attractive for an
unrelated reason — it makes definitional cycles unwritable as a side effect — and it was rejected
because it buys that by giving the two namespaces different resolution disciplines. A language
whose organising claim is that objects and morphisms are the same kind of thing, differing in what
they connect, cannot have one of them obey an ordering rule that the other does not. The asymmetry
would have had to be explained in the spec forever, and the explanation would have been "it was
convenient for the cycle checker."

**A category has no "earlier".** It is a collection of objects and morphisms with composition
defined on them — a set, not a sequence. Nothing in the definition distinguishes a morphism
introduced on the first line from one introduced on the last. Declaration order is a property of
**text files**, and a rule that gives it meaning imports an artifact of the medium into the
mathematics the language is supposed to be a notation for. The single-pass position is uniform, so
it survives the first argument, but it is uniformly wrong by this one: it imposes an order on both
namespaces rather than neither.

**It keeps `ObjectRef` and `MorphRef` distinguished on one axis only.**
[0005](0005-name-uses-are-typed-by-namespace.md) justifies those two types on exactly one ground —
the table that resolves them differs. It says nothing about *when* they resolve. The rejected
middle position would have added a second axis of difference with no record behind it, and the two
reference types would then have differed both in which table they consult and in which pass they
consult it. One distinction, recorded once, is the whole point of having two types.

**It makes the resolver one algorithm over two tables.** Collect, then resolve. The object table
and the morphism table are populated by the same walk and queried by the same rule, so there is no
"object resolution" and "morphism resolution" to keep in step as layers are added. Layer 5's third
namespace joins the same walk.

## What this does not decide

**Definitional cycles.** Order-free resolution makes this writable:

```
morphism f : A \to A = g ;
morphism g : A \to A = f ;
```

Both names resolve. Both signatures check. Nothing in §5's three rules is violated — the program is
well-typed and means nothing, because neither definition bottoms out. This record deliberately
stops here: resolution answers *does this name refer to something*, and that question is now
answered uniformly. Whether a definition is permitted to depend on itself is a separate question
with a separate answer, and it gets its own record.

What matters for the present decision is that deferring it costs nothing. Rejecting cycles now and
permitting them later is **additive** in [0001](0001-no-grouping-form-at-layer-0.md)'s sense:
programs that were errors become legal, and no program that compiled changes meaning. The
mathematics of recursion — when `f = ... f ...` has a solution, and which one — does not have to be
settled before this one can be.

## The cost, stated plainly

**Order-freeness is permanent.** This is the one direction that cannot be walked back. Relaxing an
ordering rule is additive; imposing one later is not — it breaks programs that compile today. The
decision is taken knowingly: it is the position the mathematics argues for, so there is no
expectation of wanting to retreat, but the retreat is genuinely unavailable.

**Resolution needs two passes, so a name's declaration is no longer in hand when its use is
read.** The parser can no longer resolve anything, not even in principle, and the checker cannot be
a single walk that carries a growing environment. That shape — collect, then check — is forced from
layer 0 onward, before any construct exists that makes it necessary for its own sake.

**An unresolvable name is now diagnosed further from where it was read.** Under one pass, "no such
object A" is reported at the moment the resolver reaches `A`, with everything it needs in scope.
Under two, the failure is reported in the second pass and the span has to have been carried there
from the first — which is what `ObjectRef` and `MorphRef` storing their own occurrence span is for
(0005), but it does mean the diagnostic's distance from its cause is now a property of the design
rather than an accident.

**It admits programs that read badly.** A file may use every name before declaring any of them.
Nothing in the language discourages it, and the usual defence — a style rule, or a warning — is
work this record creates and does not do.

## Rejected alternatives

**Single pass; every use follows its declaration.** Uniform across both namespaces, and it makes
cycles unwritable at no cost. Rejected because it gives declaration order a meaning the
mathematics does not have, and because the block on cycles would then be an accident of
implementation order rather than a rule — it would vanish silently the day the resolver became
two-pass for an unrelated reason.

**Two passes, with morphism references restricted to already-declared names.** The position this
record was originally going to take. It makes object order irrelevant, keeps cycles unwritable by
an explicit rule rather than a side effect, and costs one condition in the resolver. Rejected on
the first argument above: it treats the two namespaces differently on an axis unrelated to what
distinguishes them. Note what is lost with it — the explicit, visible block on cycles — which is
precisely the obligation handed to the record on definitional cycles.
