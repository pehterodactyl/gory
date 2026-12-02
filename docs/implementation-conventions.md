# Implementation conventions — Rorke

Decisions about **how the compiler is built**, as distinct from decisions about what the
language *is*. Language design lives in `notes/` (per-construct, math-first), `spec/` (current
normative truth) and `decisions/` (immutable records). Nothing here constrains the language;
everything here constrains the C++.

Append as decisions are made. Where a decision has a cost, the cost is recorded with it.

---

## Build

- **C++20.** Needed for `using enum` and compound `namespace a::b`, both of which earn their
  keep in a switch-heavy front end.
- **Debug is the default**, with AddressSanitizer and UndefinedBehaviorSanitizer on. Almost all
  work on a compiler is debugging it, and an AST is a graph of owning pointers where a
  use-after-free in a tree walk is otherwise painful to localise. `BUILD=release` gives `-O2`
  with sanitizers off, into a separate directory so switching does not force a full rebuild.
- **`-I src`**, so every `#include` is a path from the source root (`"lexer/token.hpp"`) rather
  than a relative hop. Include paths then stay stable when a file moves between phase
  directories.
- **`-MMD -MP`** header dependency tracking, so editing a header rebuilds its dependents.
- **`-Wshadow` on deliberately.** Recursive descent is full of small scopes holding
  similarly-named tokens, and a shadowed one there yields a parser that works on simple input
  and fails strangely on nested input.

## Namespaces and layout

- **One namespace per phase, nested under `rorke`:** `rorke::lex`, `rorke::parse`,
  `rorke::sema`, `rorke::ir`. Chosen over a flat `rorke::` because the AST and the IR will both
  have a composition node, and both will have a notion of object — `ast::Compose` and
  `ir::Compose` are different types with different invariants, and a flat namespace would force
  hand-written prefixes to do what namespaces exist for.
- **`rorke::ast` is a namespace too, and is not a phase.** No pass is called "ast"; the parser
  writes the tree and the checker reads it, so it belongs to neither and to both. It gets a
  namespace on the same grounds as the list above — `ast::Compose` and `ir::Compose` must be
  separable — which means the rule is really one namespace per *vocabulary*, with most
  vocabularies happening to belong to a single phase.
- **Directories mirror namespaces.** `rorke::sema::Checker` is `src/sema/checker.hpp`, so
  locating a type's file requires no thought.
- **Never `using namespace` in a header** — it leaks into every including file and discards the
  collision protection the namespaces were adopted for. Inside a `.cpp` it is fine.
- **One namespace block per header**, wrapping all declarations, with the include guard and
  `#include`s above it. An `#include` inside a namespace block textually nests that header's
  declarations into the namespace.
- **`main` stays at global scope** — a `main` inside a namespace is an ordinary function and the
  linker will not find an entry point.

## Headers and sources

- A header holds what other files need to **know**; a source file holds how something is
  **done**. Types and declarations in `.hpp`, definitions in `.cpp`.
- **String tables go in the `.cpp`.** Defined in a header, every file including it would
  recompile whenever a token kind is added — which happens at every layer.

## Switches over enumerations

- **Exhaustive, with no `default:` case.** Adding an enumerator then makes `-Wswitch` name every
  site that must handle it, instead of a silent fallthrough discovered phases downstream. This
  is the main mitigation for the fact that adding an AST or IR node touches every tree walker.
- **Every case returns; one `return` after the closing brace** for the out-of-range path,
  preceded by `assert(false && "message")`. The assert is the tripwire for a value that is not
  any enumerator (uninitialised, corrupted, or an out-of-range cast); the `return` keeps the
  function well-formed in release, where `NDEBUG` removes the assert.
- A `default:` case would make the switch exhaustive from the compiler's point of view and
  silently disable the warning that motivated all of the above.

## String literals for command spellings

**Every spelling in the command table is a raw string literal** — `R"(\circ)"`, never
`"\circ"` or `"\\circ"`. No exceptions, so there is never a case-by-case judgement about which
backslashes are dangerous.

The reason is that some of them are silent. `"\circ"` drops the backslash and warns under
`-Wall` (`\c` is not an escape), which is survivable. But `"\to"` is a **tab** followed by `o`,
`"\times"` likewise, and `"\rangle"` is a carriage return followed by `angle` — all three are
valid escapes, so they compile clean, pass `-Wall`, and leave a lexer that silently fails to
recognise the arrow. The symptom then looks like a parser bug, several phases from the cause.

Raw strings also keep the table reading as the source language, which matters because that
table is the notation's one-page summary.

## Source locations

- **Line and column, stored directly**, rather than a byte offset with a line-start table.
  Printing is then trivial. The cost is a larger `Token`; at this scale that is the better trade,
  and the decision is local to one struct if it ever needs revisiting.
- **1-based**, for both line and column, matching what editors and humans expect. Mixing 1-based
  and 0-based indexing is among the most persistent bug classes in a front end, so the rule is
  rigid rather than per-site.
- **Locations are spans, not points.** `unknown control word \crc` should underline the whole
  token rather than its first character.
- **Three fields: start line, start column, length** — not four with an end line and column.
  Length suffices because no token in this language can span a line break: there are no
  multi-line tokens and `#` comments end at the newline. If that invariant is ever broken, the
  need for a fourth field is how it will announce itself.
- **`line == 0` means "no location"**, and the default-constructed state is that sentinel rather
  than a valid line 1. Later phases synthesise nodes from no source text — desugaring will, and
  so will the normaliser when it rewrites — and the 1-based decision leaves 0 free to mean
  nowhere. Making the *default* invalid is the point: a location that was never set must not
  silently claim to be the first line of the file.
- **Cross-phase support types live in `src/support/` at plain `rorke::`**, with no phase
  sub-namespace, since locations are carried by tokens, AST nodes, IR nodes and diagnostics
  alike. `SourceLocation` is the first such type.
- Columns are counted in **bytes**, which coincides with characters because the source language
  is ASCII by decision. If non-ASCII identifiers are ever admitted, this becomes a real question.

## Naming

- **Token kinds are named after the symbol, not its grammatical role.** `Semicolon`, not
  `Terminator`. A token's kind must not presuppose its job: the parser decides the job, and a
  character may serve more than one of them later.
- **`token_kind_name` returns the enumerator's own name verbatim** — `Semicolon` maps to
  `"Semicolon"`, not `";"`. One-to-one, so any line of a token dump maps back to exactly one
  enumerator. The spelling is a separate accessor, arriving with the parser's error messages,
  and conflating them produces diagnostics reading `expected Semicolon` instead of
  `expected ';'`.

## Token stream

**The lexer tokenises the whole buffer up front into a `std::vector<Token>`**, rather than
handing out tokens on demand.

Reasons: a `--tokens` dump is then non-destructive (the stream can be printed *and* parsed,
where an on-demand lexer would be consumed by dumping); an error can look backwards at what
preceded it; and the parser needs no lookahead buffer of its own, since `peek` is an index.

Memory is not a concern at this scale — roughly 320 bytes per source line, so a thousand-line
file costs about 32 KB. Production compilers lex on demand instead, and keep tokens small and
non-owning, intern identifiers, and `mmap` sources; GCC's C++ front end is the exception that
buffers everything, because C++ requires unbounded backtracking and a sliding window cannot
serve it.

**The cost, and the discipline it requires.** With the whole vector in hand, nothing
mechanically prevents the parser from peeking four tokens ahead when a production turns
awkward — which is how a grammar stops being LL(1) without anyone deciding that it should.
Since `spec/grammar.md` is meant to be normative and checkable against the parser, the rule is
self-imposed instead: **the parser looks ahead exactly one token.** Needing more is a signal to
fix the grammar, not to peek further.

