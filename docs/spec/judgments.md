# Judgments — layer 0: categories

**Status:** normative, 2026-11-27
**Scope:** every program the front end accepts as well-typed at layer 0. Later layers add rules;
they do not retract these.
**Related:** `notes/L0-00-category.md` §1 (the axioms), §5 (the obligation this file discharges),
`spec/grammar.md` (what is well-*formed*), `decisions/0003`, `decisions/0005`, `decisions/0006`,
`decisions/0008`, `decisions/0010` (why silence works this way)

This is the current normative truth about layer 0's typing. Where a design choice is recorded
elsewhere, this file states the choice and points at the record rather than re-arguing it.

A program that satisfies `grammar.md` is **well-formed**: it matches the grammar. A program that
satisfies this file is **well-typed**: every composite's ends meet, and every body is what its
declaration claims. The two are independent — `morphism f : A \to B = \id_{A} ;` is impeccably
well-formed and is rejected here.

---

## Notation

**There is no typing context.** The language is point-free: no construct binds a name inside an
expression, so there is nothing for a context to carry. Judgments are

```
e : A \to B
```

read "the morphism expression `e` has domain `A` and codomain `B`", and *not*
`\Gamma \vdash e : A \to B`. The consequences are worth stating because their absence is the
whole character of the system: there is no variable rule, no substitution lemma, no
alpha-equivalence, no shadowing, and — because the backslash sigil partitions primitives from
user identifiers — no reserved-word list.

What replaces the context is the program's own declarations, which are fixed before any rule
fires. Two premises refer to them:

| Premise | Means |
| --- | --- |
| `declared A` | the program contains `object A ;` |
| `declared f : A \to B` | the program contains `morphism f : A \to B` with or without a body |

Both are decided by name resolution before typing begins, so neither is a premise typing has to
discharge — see **Presuppositions** below.

`A`, `B`, `C` range over **declared objects, not names**. Two occurrences of `A` in one rule mean
the same declared object, compared by identity. By `decisions/0005` a name denotes a declaration,
and identity is the only relation the axioms give on objects — there is nothing else to compare.
So layer 0 has no subtyping, no coercion and no least upper bound: the type system is a set with
equality, not a lattice.

A judgment with a turnstile — `⊢ d` — says the declaration `d` is well-typed.

---

## The rules

Three rules for expressions, matching the three forms `grammar.md` admits for
`atomic morphism` and `morphism expression`.

### T-REF — signature lookup

```
      declared f : A \to B
    ────────────────────────
         f : A \to B
```

### T-ID — identity

```
          declared A
    ────────────────────────
      \id_{A} : A \to A
```

### T-COMP — composition

```
      g : B \to C        f : A \to B
    ──────────────────────────────────
         g \circ f : A \to C
```

Three rules for declarations. A **program** is well-typed exactly when every one of its
declarations is.

### D-OBJ

```
    ────────────────
      ⊢ object A ;
```

### D-GEN — a declaration with no body

```
      declared A        declared B
    ────────────────────────────────────
      ⊢ morphism f : A \to B ;
```

### D-DEF — a declaration with a body

```
      declared A    declared B    e : A \to B
    ───────────────────────────────────────────────
         ⊢ morphism f : A \to B = e ;
```

---

## Notes on the rules

### These rules check; they do not infer

`decisions/0003` makes signatures mandatory, which is what makes T-REF's premise *always
available*: every declared morphism has a type before any body is read. So `f : A \to B` is
never a conclusion the system has to search for — it is read off the declaration.

The practical content: in D-DEF, `A \to B` is known from the declaration and `e`'s signature is
derived independently, then the two are compared. The body is measured against a claim the
program already made. Nothing here solves for an unknown type, so there are no metavariables,
no unification and no principal types.

### T-REF reads the declaration, never the body

This is the single most consequential line in the file, and three properties follow from it.

**The rules are not recursive across declarations.** The derivation tree for one declaration
never descends into another's body. Its depth is bounded by the depth of the expression being
typed, never by the size of the program.

**They therefore apply to cyclic programs.** `morphism f : A \to B = f ;` has a perfectly good
derivation — T-REF gives the body `A \to B` from `f`'s own declaration, and D-DEF is satisfied.
It is still rejected, by `decisions/0008`, as a definition that never bottoms out. A cycle is
neither a name error nor a type error, which is exactly 0008's argument; this file is where that
claim becomes checkable. Pinned by `tests/sema/cycletype.err`, whose only diagnostic is the
cycle.

**Declarations may be checked in any order, independently.** No declaration's typing can be
affected by another's body, so an ill-typed body cannot cascade. `decisions/0006` already
removed order from resolution; this removes it from typing for a different reason.

### T-COMP is the only rule that can fail

T-REF and T-ID have premises that resolution has already discharged (below). T-COMP has a
premise that is a genuine obligation: the `B` in `g : B \to C` and the `B` in `f : A \to B` must
be the same declared object.

That is not a mismatch of values dressed up as a type error. §1's second consequence states it
directly — `\circ` is defined only on `Hom(B, C) \times Hom(A, B)`, so composition is a
**partial operation** on morphisms, and T-COMP's premise asks whether the composition map being
invoked exists at all. At layer 0 the entire typing discipline is the domain condition of
composition; a later layer's notation will add rules, and this one will still be the only rule
inherited from the axioms themselves.

### The rules form a function, not a search

`decisions/0004` makes the set of expression forms closed, and the three conclusions
`f`, `\id_{A}`, `g \circ f` are syntactically disjoint. So **at most one rule applies to any
expression**, every derivation is unique, and nothing backtracks. Adding a notation at a later
layer adds a rule with a disjoint conclusion; it cannot make an existing derivation ambiguous.

### T-ID gives the identity a signature, not its laws

`\id_{A} : A \to A` says where the identity lives. It does not say that composing with it does
nothing — that is `L0-CAT-IDL` and `L0-CAT-IDR` in §6, and it is a claim about *equality of
morphisms*, which no judgment in this file makes. A hypothetical implementation that gave
`\id_{A}` the right signature and the wrong behaviour would satisfy every rule here.

---

## Presuppositions

`declared A` and `declared f : A \to B` are **not** obligations this file discharges. They are
decided by name resolution, which runs first and reports its own failures, and the rules
presuppose them.

The consequence is a rule about *silence*. When a premise of that kind cannot be met, there is no
derivation — and no diagnostic from typing either, because resolution has already reported the
same fact. An absent derivation means "a diagnostic has already been issued for this
subexpression", never "ask again". `decisions/0010` is where that choice is argued, including why
the implementation makes it an empty `std::optional` rather than an error type. Two commitments
follow, both frozen in goldens:

- An undeclared name yields resolution's diagnostic alone, never resolution's plus typing's —
  one per name, so `tests/sema/undefcomp.err` has two lines for `g \circ h` with both undeclared
  and `tests/sema/undefref.err` has one.
- A failure *inside* an expression suppresses the enclosing rules, because there is no signature
  to hand upward. `k \circ g \circ f` with one bad join is one diagnostic, not three —
  `tests/sema/suppress.err`.

Suppression stops at the declaration boundary. A declaration whose signature names an undeclared
object still has its body typed, so an unrelated bad join inside it is still reported —
`tests/sema/sigjoin.err` has two diagnostics, one from resolution and one from T-COMP.

---

## Diagnostics

What an unmet premise produces, with the golden that fixes it:

| Premise unmet | Reported at | Golden |
| --- | --- | --- |
| T-COMP: the two `B`s differ | the `\circ` operator's own span | `tests/sema/badjoin.err` |
| D-DEF: `e`'s signature is not `A \to B` | the declared name | `tests/sema/mismatch.err` |

**A signature mismatch is one diagnostic, not one per disagreeing end.** `morphism k : B \to C =
f ;` with `f : A \to B` disagrees at both ends and is reported once, naming both signatures in
full. The reason is in the rule: D-DEF's premise is a single judgment about the pair, so neither
object is individually at fault. This is deliberately unlike resolution, which reports an
undeclared domain and an undeclared codomain separately — undeclaredness is a property of each
name alone. `tests/sema/mismatch.err` holds all three shapes (domain only, codomain only, both)
and has exactly three lines.

---

## What this file deliberately does not say

Collected so that a reader does not mistake silence for permission:

| Question | Where it is answered |
| --- | --- |
| Whether a name refers to anything at all | name resolution; `decisions/0005`, `decisions/0006` |
| Whether a definition bottoms out | `decisions/0008` — it must; a derivation exists either way |
| Whether two morphisms are **equal** | `notes/L0-00-category.md` §6 — no judgment here is an equality |
| Whether `\id_{A}` behaves as an identity | §6, `L0-CAT-IDL` and `L0-CAT-IDR` |
| Which parse tree `g \circ f \circ h` has | `decisions/0002` — left-nested; T-COMP is agnostic |
| Whether declaration order matters | `decisions/0006` — it does not, here or anywhere |
| What a morphism *is* | nothing: §1's third consequence. These rules never evaluate |

---

## Rule functions

One function per rule, mirroring `grammar.md`'s parse-function table. All live in
`src/sema/check.cpp`, inside `Checker::TypeWalk`.

| Rule | Function |
| --- | --- |
| T-REF | `ExprVisitor::operator()(const ast::MorphRef&)`, via `declared_signature` |
| T-ID | `ExprVisitor::operator()(const ast::IdMorph&)` |
| T-COMP | `ExprVisitor::operator()(const ast::Compose&)` |
| D-OBJ | `TypeWalk::operator()(const ast::ObjectDecl&)` — empty, as the rule has no premises |
| D-GEN | `TypeWalk::operator()(const ast::MorphismDecl&)`, the early return when there is no body |
| D-DEF | `TypeWalk::operator()(const ast::MorphismDecl&)`, then `check_signature` |

`declared A` and `declared f : A \to B` have no function here; they are
`SymbolTable::lookup_object` and `SymbolTable::lookup_morphism`, discharged by pass 2.

The judgment `e : A \to B` is `TypeWalk::type_of`, returning `Signature` — the ordered pair of
objects that indexes the hom-set, or nothing when no derivation exists.
