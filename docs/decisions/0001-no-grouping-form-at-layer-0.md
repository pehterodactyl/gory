# 0001 — No grouping form at layer 0

**Status:** accepted, 2026-10-25
**Affects:** `docs/notes/L0-00-category.md` §4, the lexer's terminal set, the morphism grammar

## Context

Layer 0's morphism grammar has exactly one infix operator, `\circ`, and every other morphism
form is atomic or self-delimiting. The original §4 inventory listed a grouping form among the
productions layer 0 needs.

But §6's associativity law makes grouping **semantically inert**: `(f \circ g) \circ h` and
`f \circ (g \circ h)` denote the same morphism, and with no second infix operator there is no
precedence for parentheses to disambiguate either. A grouping form at this layer would therefore
let a programmer write a structure that the semantics immediately discards — notation with no
denotation behind it.

## Decision

Layer 0 has **no grouping form**. Parentheses are not terminals, and the morphism grammar is
four productions: the two declaration forms, the atomic morphism form, and the infix `\circ`
form.

## Why deferring is safe

Adding grouping later is **purely additive**:

- two terminals and two `TokenKind` enumerators, each with one entry in `punctuation()` and one
  arm in `token_kind_name()`;
- one grammar production, which — because associativity makes grouping inert — produces only
  tree shapes the parser already builds.

Nothing written before the addition becomes wrong. No existing production changes, no IR node
changes, no normalizer rule changes.

## The cost, and the constraint that keeps it paid

That additivity holds on one condition: **the IR must discard grouping.** No node may record
that the user wrote parentheses — not for pretty-printing round-trips, not to echo source text
back inside a diagnostic.

The moment a node remembers source grouping, parentheses stop being notation and become data.
Adding them would then change the IR and everything that walks it, rather than extending the
grammar. This is a standing constraint on the IR, not a note about parentheses, and it is the
reason this record exists rather than the decision simply being made in passing.

## Rejected alternative

Adding parentheses now, on the grounds that users will expect them. Rejected because the
expectation is borrowed from languages where grouping carries information, and layer 0 is the
one place where it demonstrably cannot. Revisit when a second infix operator makes precedence a
real question — layer 3's `\curry` against `\circ` is the first candidate.
