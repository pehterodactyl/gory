# Grammar — layer 0: categories

**Status:** normative, 2026-11-01
**Scope:** every program the front end accepts at layer 0. Later layers extend this file;
they do not replace it.
**Related:** `notes/L0-00-category.md` §4 (surface forms), `spec/judgments.md` (what is
well-*typed*), `decisions/0001`, `decisions/0002`, `decisions/0003`

This is the current normative truth about layer 0's surface syntax. Where a design choice is
recorded elsewhere, this file states the choice and points at the record rather than
re-arguing it.

---

## Notation

ISO 14977 Extended BNF, with three conventions:

- **Every terminal is quoted**, including the ones that collide with EBNF's own metasymbols —
  `";"`, `"="`, `"{"`, `"}"`. The collision is real: `;` ends a production *and* terminates a
  declaration in gory. Quoting uniformly means a reader never has to work out which role a
  character is playing, at the price of some visual noise on the keywords.
- **`? ... ?` is a special sequence**, EBNF's escape hatch for something the notation cannot
  express. Two appear here, both standing for a token the lexer produces rather than a literal
  string of characters.
- **Nonterminals are lowercase words with spaces**, which is why they are never confusable with
  the quoted terminals.

Terminals are written as they appear in source, so `"\to"` is a backslash followed by `to` —
the lexer's command token, not an escape.

---

## The grammar

```ebnf
program = { object declaration | morphism declaration }, ? end of input ? ;

object declaration = "object", name, ";" ;

morphism declaration = "morphism", name, ":", name, "\to", name,
                       [ "=", morphism expression ], ";" ;

morphism expression = atomic morphism, { "\circ", atomic morphism } ;

atomic morphism = name
                | "\id", "_", "{", name, "}" ;

name = ? identifier token ? ;
```

---

## Notes on the productions

### `program`

`{ ... }` permits zero repetitions, so **a file with no declarations is a legal program** — the
empty signature, a category with no objects and no morphisms. This is not a degenerate case
admitted by accident; it is the initial object of the space of signatures, and
`rorke/tests/lex/empty.gry` exists to hold the implementation to it.

`? end of input ?` is named explicitly rather than left implicit. Without it the production
would be satisfied by a prefix of the file, and "the parser consumed three declarations and
stopped" would be an accepting run. Naming it makes reaching the end of input an obligation,
which is what the `Eof` token is for.

There is deliberately **no `declaration` nonterminal** factored out of the alternation. With two
forms it would be a one-token dispatch and nothing else; if a later layer adds a third form it
can be factored out then, which is a purely additive change.

### `object declaration`

The simplest production in the language: a keyword, the name being introduced, a terminator. No
nonterminal stands for the object itself, because at layer 0 an object *is* a bare name. Layer 1
gives objects structure (products, sums), and when it does, the single `name` in `atomic
morphism`'s subscript is the only site that has to become an `object` nonterminal.

### `morphism declaration`

**The signature is mandatory and the body is optional** — `decisions/0003`. That asymmetry is
visible in the production: the signature sits outside the `[ ]`, the body inside it. Two
consequences follow from the shape:

- A declaration with no body is a **declared morphism with no definition** — a generator of the
  category, assumed to exist and constrained only by its signature. That is the normal case in a
  presented category, not an error.
- Because the signature is always present, the declared type is a **refutable claim**: a body is
  checked against it rather than defining it. This matters most where it is easiest to miss —
  point-free bodies contain no names to attach a diagnostic to, so without a declared type there
  would be nothing to disagree with.

The signature is written **inline** rather than as a separate `signature` nonterminal, for the
same reason `declaration` was not factored out: at layer 0 both sides of `\to` are bare names,
and a nonterminal that aliases `name` carries no information.

### `morphism expression`

**The repetition form does not state the nesting, and cannot.** `atomic morphism, { "\circ",
atomic morphism }` and a right-recursive spelling accept exactly the same strings, so the EBNF
here is silent on a question that the parser and the IR must answer.

The answer is `decisions/0002`: **composition nests left**, and the IR's composition node is
binary. `f \circ g \circ h` parses as `(f \circ g) \circ h`, and left-nested is the canonical
shape a normal form takes. This is an obligation on `parse_morphism_expression`, not something a
reader can verify against the grammar text — which is why it is written here in prose.

Nesting is semantically free (`L0-CAT-ASSOC` makes both trees denote the same morphism) and
syntactically mandatory (the parser must emit *some* tree). The choice is made for canonical
form, not for meaning.

### `atomic morphism`

"Atomic" is a property of the grammar, not a keyword: it names the operand rung of the
expression ladder — the smallest thing `\circ` can take on either side, and the base case that
stops `morphism expression` recursing. Layer 0 has exactly two operands, and they differ in
where they come from:

- a **name**, which must have been introduced by a `morphism declaration`
- **`\id_{A}`**, which is introduced by nothing, because the notation constructs it. There is no
  declaration of an identity anywhere in a program; `\id` plus an object is a complete morphism.

The subscript is **mandatory**. `\id` alone is not a morphism — identity is indexed by the object
it sits on, and an unindexed `\id` names a family rather than an element of it.

`\id`, `"_"`, `"{"`, `"}"` are four separate tokens, which is a lexical fact worth stating here
because it is invisible in the surface text: the lexer does not treat `\id_{A}` as one unit, so
`\id _ { A }` with spaces is the same program.

This production is a **leaf** — nothing in it recurses back to `morphism expression`. That is a
consequence of `decisions/0001`: with no grouping form at layer 0, the ladder has two rungs and
the bottom one is genuinely terminal, so `parse_atomic_morphism` is a flat switch with no
recursive call. Adding parentheses later is precisely the change that closes the ladder into a
cycle, by giving this production a `"(", morphism expression, ")"` alternative.

### `name`

`name` expands to a single token and therefore gets **no parse function** — it is here as a
production only so the other productions can refer to it by role instead of repeating a special
sequence four times.

**The grammar cannot distinguish an object name from a morphism name.** All four occurrences are
the same `Identifier` token: the two flanking `\to` must denote objects, the one after
`"morphism"` introduces a morphism, the one in `\id`'s subscript must denote an object. None of
that is expressible here, and the grammar should not look as though it enforces it. Separating
the two namespaces is the type checker's obligation, and the error "that is an object, not a
morphism" is a semantic diagnostic, never a syntax error.

---

## What this grammar deliberately does not say

Collected so that a reader does not mistake silence for permission:

| Question | Where it is answered |
| --- | --- |
| Which way `\circ` nests | `decisions/0002`, and the prose above |
| Whether a name denotes an object or a morphism | the type checker |
| Whether a composite's ends actually match | the type checker (`L0-CAT-*` need well-typed input) |
| Whether a name refers to anything at all | the type checker |
| Whether a name must be declared *before* use | `decisions/0006` — it need not; order carries no meaning |
| Whether a definition may depend on itself | `decisions/0008` — it may not; rejected by sema's third pass |
| Grouping with parentheses | `decisions/0001` — absent at layer 0, purely additive later |

---

## Parse functions

One function per nonterminal that has one, per §4's rule:

| Nonterminal | Function |
| --- | --- |
| `program` | `parse_program` |
| `object declaration` | `parse_object_declaration` |
| `morphism declaration` | `parse_morphism_declaration` |
| `morphism expression` | `parse_morphism_expression` |
| `atomic morphism` | `parse_atomic_morphism` |

`name` has none; it is a token test at the point of use.
