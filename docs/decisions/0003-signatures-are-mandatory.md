# 0003 — Morphism declarations always carry a signature

**Status:** accepted, 2026-10-31
**Affects:** `docs/notes/L0-00-category.md` §4 and §5, the morphism-declaration production, the
type checker's obligation at layer 0

## Context

A generator has no choice: with no body, its signature is the only statement of its type. A
derived morphism does. `morphism g = f \circ h ;` has a domain and codomain that composition
**determines**, so the signature is recoverable rather than necessary, and the grammar could
have made it optional for bodied declarations.

## Decision

**Every morphism declaration carries a signature**, body or not. The declaration is one
production in which the body is the only optional element.

## Why

**It keeps the grammar free of unreachable nonsense.** Signature and body as independent options
give four shapes, and one of them — no signature *and* no body — declares a morphism with
neither a type nor a definition, which means nothing. The grammar would then either admit it and
delegate the rejection to sema, or need two productions to exclude it structurally. Making the
signature mandatory collapses this to two legal shapes, with the meaningless one not expressible
at all. This is the same preference recorded in §4's single-`morphism`-keyword note: let the
grammar exclude what cannot mean anything, rather than parse it and reject it later.

**It makes the declared type a refutable claim.** The checker computes the type of the body and
compares it against what was written, so an inconsistency is reported at the declaration that
is wrong. Under inference there is nothing to compare against — a mistyped composition is simply
given whatever type it happens to have, and the error surfaces at some later use.

That matters more here than it would in a language with variables. Point-free code has **no
names inside a morphism body** to anchor a diagnostic to; a long `\circ` chain is a single
expression with nothing to point at but positions. A declared type per definition is most of
what makes layer-0 diagnostics locatable at all.

## The cost, stated plainly

**Redundancy.** `morphism g : A \to C = f \circ h ;` restates what composition already fixes.
A change to `f`'s codomain then produces an error at `g`, which is in a real sense not `g`'s
fault — the declaration is now inconsistent with a body that did not change. Localization is
bought with verbosity, and with error messages that sometimes name the wrong declaration as the
site of a problem introduced elsewhere.

**And it spends a spelling.** §4 records that "declared without a body" now *means* generator,
so that syntactic slot is gone. This decision spends the parallel one: "declared without a
signature" is now a syntax error rather than a request to infer. If type inference is ever
wanted — and it becomes tempting as soon as composition chains get long — it will need a
distinct marker rather than the natural spelling of omitting the type.

## Consequence for §5

Layer 0's three judgment rules were listed as signature lookup, identity, and composition. This
decision adds the obligation that ties them together: the composition rule derives a type for
the body, and the declaration rule **checks** that derived type against the declared one. The
checker is therefore bidirectional in the weakest sense — inference inside a body, checking at
the declaration boundary — and layer 0 is the right place to establish that shape, before any
construct exists for which inference is genuinely hard.

## Rejected alternative

Optional signatures on bodied declarations, inferred from the composite. Rejected on the three
grounds above: it admits a meaningless fourth shape, it removes the only refutable claim in a
declaration, and it leaves diagnostics with nothing to anchor to in a language that has no
variable names. Revisit only alongside a deliberate marker for "infer this", never by relaxing
the production.
