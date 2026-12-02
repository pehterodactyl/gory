# 0007 — Parse errors recover at declaration boundaries

**Status:** accepted, 2026-11-07
**Affects:** `src/parse/`, `docs/spec/grammar.md`'s parse-function table, the driver in
`src/main.cpp`

## Context

The lexer already chose a policy for malformed input, and `lexer.cpp` records why it is allowed to:

> Lexical error recovery is nearly free, which is why scanning continues: token boundaries do not
> depend on the token being valid. The TeX rule says exactly where `\frobnicate` ends, so after
> reporting it the next token starts in a known-good place. **A parse error has no such property,
> which is why parsers often do stop early.**

That last sentence is the question this record answers. A parser that misreads one declaration has
no general way to know where the next one begins — it may be mid-expression, mid-signature, or
several tokens past something it should have stopped at — and a wrong guess produces a cascade of
diagnostics about a program that has one mistake in it.

Layer 0 is the case where the objection does not apply. **Every declaration ends in `;`**, and
[0001](0001-no-grouping-form-at-layer-0.md) means there is no grouping construct, so there is
nothing nested to be lost inside: a semicolon at layer 0 cannot occur anywhere but the end of a
declaration. A declaration boundary is therefore a known-good restart point in exactly the sense
a token boundary is for the lexer. The property the comment above says parsers lack, this grammar
happens to have.

## Decision

**The parser recovers and continues.** On a malformed declaration it reports, abandons that
declaration, skips forward past the next `;`, and resumes. One run reports as many errors as the
file has declarations.

Four consequences, which together fix the shape of every function in `src/parse/`:

**Parse functions return `std::optional`.** `nullopt` means *reported, nothing to build*. It does
**not** mean abort — the same contract the lexer's scanners already carry.

**No node in the AST represents a parse failure.** There is no `ast::Error`, no "invalid"
alternative in any variant. `token.hpp` already took this position one phase down: the scanners
return an optional "so that no enumerator exists which can never legally reach the parser." The
same argument applies with the phases shifted — no node type exists that cannot legally reach the
checker, so the checker never has to ask whether its input parsed.

**The abort decision is made once, at the end.** A run that produced any `Severity::Error`
diagnostic yields `nullopt` instead of a `Program`, by the same test `tokenize()` already applies.
A partially built tree is therefore never handed to the checker, although one is built internally
and thrown away.

**Resynchronisation lives in the `program` loop, not in the function that failed.** The loop is
the only place that knows a declaration boundary is where it is safe to resume. A declaration
parser reports and returns `nullopt`; it does not reposition the cursor.

## Why

**It is worth more than one diagnostic per run.** A file with four mistakes should say so. This is
the whole benefit, and at layer 0 it is nearly free, which is the only reason it is taken.

**It keeps one error contract across the front end.** The lexer's scanners and the parser's
productions now mean the same thing by `nullopt`, gate on severity in the same way, and leave
rendering to the driver. There is one convention to learn and one place — a severity test at the
end of a phase — where "did this fail" is decided. A parser that aborted on first error would
answer the same question in a second way.

**Recovery in the loop keeps every other function single-purpose.** A declaration parser that both
reported and skipped would have two jobs, and the sub-parsers must *not* skip: an expression parser
that resynchronised on `;` would consume the terminator its caller is about to require, so the
caller's own error path would then report a second, invented problem. Confining the skip to one
function makes that mistake unavailable rather than merely discouraged.

**It costs nothing to walk back.** Stopping early later is a change to one loop. Nothing in the
grammar, the AST or the diagnostics depends on recovery existing.

## The cost, stated plainly

**A missing semicolon swallows the next declaration.** This is the real failure mode, and it is
not hypothetical: `object A` with no terminator means the skip runs to the `;` belonging to the
declaration *after* it, so a single omitted character costs two declarations and produces a second
diagnostic — probably about an undeclared name — that the programmer did not cause. Recovery turns
one mistake into one error plus one lie.

**Later diagnostics are less trustworthy than the first.** Everything after the first error is
reported about a program the parser is guessing at. The first diagnostic in a run is evidence; the
rest are hypotheses, and nothing in the output distinguishes them.

**A declaration is lost entirely, not partially.** `morphism f : A \to ;` yields no node at all,
so the checker never learns that `f` was declared, and every later use of `f` reports "no such
morphism" on top of the parse error. The alternative — a node with holes in it — was rejected
below, but the cost of rejecting it is this pile-up.

**The internal tree is built and discarded.** Work is done on declarations that will never be
checked, because the gate is at the end rather than at the first failure. Irrelevant at this scale
and worth knowing before anyone measures.

## Rejected alternatives

**Stop at the first error.** What the lexer's comment anticipates, and the right choice for a
grammar with nesting, where no cheap restart point exists. Rejected because this grammar has one,
and because one-error-per-run is a poor experience for the sake of a guard the language does not
currently need. Revisit if a later layer introduces a construct in which `;` can appear anywhere
but the end of a declaration — that single change invalidates the premise of this record.

**An error-tolerant tree: an `ast::Error` node, or nodes with optional holes.** This is what an
editor-facing parser does, so that a half-typed file still yields something to analyse. Rejected
for layer 0 on the grounds `token.hpp` already gives: every node type in the AST should be one the
checker can legally receive, so that no pass has to begin by asking whether its input is real.
Reconsider only alongside an actual language-server requirement, and expect it to be a change to
every visitor, since 0004 forbids a generic fallback branch that would otherwise absorb a new
alternative silently.
