# L0-00 — Category

**Layer 0.** Objects, morphisms, identity, composition. Nothing else.

**Status:** scaffold. Sections marked TODO are yours to write; sections marked SETTLED record
decisions already made; sections marked OPEN or BLOCKED name what is holding them up.

Per the docs conventions, this note must be complete through §6 before any layer-0 construct
is implemented. There is no "open questions" section — unresolved questions live on paper, and
resolved ones land in `docs/decisions/`.

---

## 1. Mathematical statement

**TODO.** This is the section the whole note exists for, and it is yours to write.

For composition to be genuinely pinned down rather than gestured at, this section has to give
the full definition: a collection of objects; for each *ordered* pair of objects `A`, `B` a
collection of morphisms `Hom(A, B)`; for each object `A` a distinguished morphism
`\id_A \in Hom(A, A)`; an operation taking `Hom(B, C) \times Hom(A, B)` to `Hom(A, C)`; and the
three axioms relating them (associativity and the two identity laws, stated in §6).

Four points to make explicit. Each is easy to leave out, and each one costs you something
specific later if you do:

1. **Hom-sets are indexed by ordered pairs of objects, and `\id` is indexed by a single
   object.** Writing this plainly is what makes the subscript question in §3 visible as a
   design decision rather than a notational accident.

2. **Composition is a partial operation at the surface.** `\circ` is defined only on
   `Hom(B, C) \times Hom(A, B)`. This means the type checker *is* the domain condition of
   composition — so the "cannot compose" diagnostic has precise mathematical content, and can
   eventually be phrased in those terms rather than as a generic type mismatch.

3. **Nothing in the axioms says morphisms are functions.** If the interpreter later treats a
   morphism as a function on values, that is a *choice of model*, not something the axioms
   force. Keeping this distinction explicit from layer 0 is the difference between a
   categorical language and a functional language with unusual punctuation — and it is the
   claim the Esolang Wiki page will want to rest on.

4. **The well-typed terms of this language form a category.** Declared objects are the objects;
   well-typed morphism expressions are the morphisms; the laws in §6 are the quotient. The
   normalizer computes normal forms in that quotient. Once this is stated, every later artifact
   has a home: the IR is a presentation of this category, the normalizer is its equational
   theory, and "is the optimizer correct?" becomes a question with a precise answer.

**What this section is now obliged to say.** The four points above were written before layer 0
was implemented. Since then, specific claims elsewhere have been resting on §1, so this is no
longer a blank page — it is a page with a specification. Each item below is something another
artifact already asserts §1 says.

**The numbering of the consequences above is load-bearing.** `docs/spec/judgments.md` cites
"§1's second consequence" for composition's partiality and "§1's third consequence" for the
claim that these rules never evaluate. Reordering or renumbering that list breaks two
references in a normative document, silently.

| # | §1 must establish | because |
|---|---|---|
| a | **Hom-sets are pairwise disjoint** — `Hom(A, B)` and `Hom(C, D)` share no element unless `A = C` and `B = D` | `docs/decisions/0009-identity-nodes-survive-normalization.md` says "which §1 makes disjoint collections"; §6 says "equality is per-hom-set, by §1's disjointness" |
| b | **A morphism is an *element of* a hom-set, and the hom-sets are fixed in advance by the signature** | `docs/decisions/0008-definitional-cycles-are-rejected.md`'s whole argument: `f = g, g = f` resolves and types and still makes no claim, because `Hom(A, A)` exists before any body does |
| c | **`\circ` is defined exactly on `Hom(B, C) \times Hom(A, B)`**, and `g \circ f` is "f then g" | consequence 2 above, cited by `judgments.md` and by `check.cpp`'s composition branch for the direction |
| d | **The axioms do not say morphisms are functions** | consequence 3 above, cited by `judgments.md`'s "what a morphism *is*" row |
| e | **Each object has exactly one identity, supplied by the structure rather than declared** | `rorke/src/ir/ir.hpp` says `\id_A` "comes from §1 rather than from the program"; uniqueness is why 0009 can say the question of two identities on one object does not arise |
| f | **The collections may be empty** — the empty category is a category | three places assert an empty program is legal "which notes §1 says": `ast/print.hpp`, `sema/print.hpp`, `ast.hpp` |
| g | **Objects carry no structure**, so identity of objects is the only comparison available | `judgments.md` compares objects by identity, which `decisions/0005` makes well-defined but §1 is what makes it *sufficient* |
| h | **What "free on the declared generators" means** | §6 claims the three laws are the *complete* theory, and that claim is the free-category result. §7 states it; nothing yet defines it |

Two of those are worth singling out.

**(a) is the one that is not forced.** Several standard presentations of a category do not
stipulate disjointness: take morphisms as one collection with `dom` and `cod` functions on it and
disjointness is automatic, but take hom-sets as primitive and it has to be *asserted*. Which
presentation §1 picks therefore decides whether four downstream artifacts rest on an axiom or on
a convention — and if it is a convention, 0009's soundness argument needs rewording rather than
just citing.

**(h) is the only item with no existing text at all.** §6 and §7 both lean on the free-category
result and neither defines it. Stating it also settles what the hom-sets of a layer-0 program
actually *are*, which 0008 needs when it reasons about `Hom(A, A)` being a singleton.

**Self-containment test:** a reader must be able to follow this section without the paper notes
beside them. The paper holds the working; the note must still state the definition in full and
name every choice made.

---

## 2. Why this abstraction

**TODO.** What the category axioms buy, and what breaks without them.

**What the project has already answered for you.** Unlike §1, this section's content now mostly
exists as decisions and can be assembled rather than invented. Four payoffs are already
recorded, each with its cost written down beside it:

- **Termination without a recursion policy.** No construct needs a fixed point, so rejecting
  cycles is enough to make every layer-0 program terminate — `decisions/0008`, which also states
  plainly what it costs: mutual recursion is unwritable.
- **Decidable equality, computed rather than searched.** §6, via canonical normal forms.
- **A type error with precise mathematical content.** The "cannot compose" diagnostic *is*
  composition's domain condition, not a generic mismatch — §1's consequence 2, and
  `judgments.md`'s T-COMP is the only rule that can fail.
- **Laws that are theorems rather than representation artifacts.** `decisions/0002` turns down
  the n-ary composition node precisely so `L0-CAT-ASSOC` has test content, which is the
  sharpest available answer to "what does the abstraction buy" — it buys something falsifiable.

What is missing is the other half of the section's title: **what breaks without them.** Nothing
in the project records that, because nothing had to. The honest version probably has to name what
is given up by *having* them, too — layer 0 cannot express a value, a function application, or a
choice, and the axioms are what forbid it.

---

## 3. Notation

**SETTLED.** Composition is written in mathematical order: `g \circ f` denotes `f` first, then
`g`. Source is the TeX encoding of standard mathematical notation; `\circ` is a closed-set
command, lexed by TeX's control-word rule (backslash followed by a maximal run of letters).

**SETTLED.** Identity is `\id_{A}` — an **explicitly indexed family**, not a polymorphic schema.
Every morphism expression therefore determines its own domain and codomain from its own syntax.
Nothing is inferred.

Consequences of the indexing decision, which reach well past layer 0:

- **The type checker contains no unification.** No type variables, no substitution, no occurs
  check, no instantiation, no polymorphism. Checking is a single bottom-up synthesis pass:
  compute each node's domain and codomain from its children's, and compare. Errors are
  maximally local — a node either agrees with its children or it does not.
- **The declaration signature becomes a redundant check rather than load-bearing.** Since the
  body determines its own type, `morphism f : A \to B = ...` is verified against the body rather
  than used to infer it. Keep signatures mandatory anyway: they localize errors and they are
  the documentation. But note that nothing would break if they were made optional later.
- **Name resolution now reaches inside expressions.** An index is an object name, so `\id_{Foo}`
  with `Foo` undeclared is a resolution error found in the middle of a morphism body, not just
  at a declaration head.
- **Every indexed primitive must carry its full index**, which at later layers means more than
  one: a projection is determined by an ordered *pair* of objects, so `\pi_1` alone is not a
  morphism, `\pi_{1,A,B}` is.

**SETTLED.** Subscripts are **always braced**: `\id_{A}`, and at later layers `\pi_{1,A,B}`.
One spelling rather than two. TeX's own rule would allow a bare single token (`\id_A`) and
require braces otherwise, which guarantees the examples in these documents eventually drift
between the two forms; requiring braces unconditionally costs two characters per index and
removes the possibility.

**SETTLED.** Index shapes are given by **one grammar production per indexed command**, not by
a single general subscript mechanism. The command set is closed, so this is finite and complete:

    identity   = "\id" , "_" , "{" , object , "}" ;
    projection = "\pi" , "_" , "{" , position , "," , object , "," , object , "}" ;
    position   = "1" | "2" ;

The reason is that the index lists are **heterogeneous**. For most primitives every index is an
object, but a projection's first index is a position selector, and `1` is not an object. That
falls out of the lexing rule already adopted: TeX control words are letters only, so `\pi_1`
cannot be a single token — the digit has nowhere to live except inside the subscript, beside
genuine object indices. The two sorts also do different jobs: the objects say *which instance of
the family*, while the selector says *which family*, since `\pi_1` and `\pi_2` have different
codomains and so are not members of one family the way `\id_{A}` and `\id_{B}` are.

A single permissive production — a braced list of either numerals or objects — would parse
`\pi_{A,1,B}` and `\id_{1,2,3}` and have to reject them later, which pushes index arity and sort
out of the grammar and into the checker. Per-command productions keep a malformed index a
*syntax* error, where it belongs, and keep `docs/spec/grammar.md` genuinely normative rather
than a partial description that the checker completes.

The cost is roughly a dozen short productions across all layers, and the loss of a uniform
subscript rule. That uniformity was never needed: each later layer simply adds its own
production, and layer 5's `\eta_{A}` is one more rule rather than a new mechanism.

Rejected: `\pi^{1}_{A,B}`, which separates selector from instance correctly but introduces
superscripts and collides with `B^A` if exponential objects ever want that notation; and
`\fst_{A,B}` / `\snd_{A,B}`, which makes every index list uniformly objects but abandons the
standard notation, contrary to the principle that the source is the TeX encoding of standard
mathematics.

One structural consequence for §4: **an index is a full object expression, not merely an
identifier.** Identity on a product is `\id_{A \times B}`. So the morphism grammar references
the object grammar, and the two are mutually recursive — worth knowing before laying out the
parse functions, since it means the morphism parser cannot be written in isolation from the
object parser.

## 4. Grammar delta

**WRITTEN.** The productions below are now normative in `docs/spec/grammar.md`, in ISO/IEC
14977. This section remains the *why*; the spec file is the current truth about the form.

Layer 0's indexed form is `\id` followed by `_` followed by a braced object expression, so the
terminals `_`, `{` and `}` enter the lexer here, and the subscript production references the
object grammar. Layer 0 contributes exactly one indexed production, for `\id`; the projections
and injections each bring their own at layers 1 and 2.

Layer 0 needs six productions: the whole program, the declaration forms for objects and
morphisms, the one infix form for `\circ`, an atomic morphism form for identifiers and for
`\id`, and a name. The last is the only one that expands to a single token, and so the only one
that does not earn a parse function — it is a production purely so the other five can name the
role an identifier is playing.

**SETTLED: no grouping form** — see `docs/decisions/0001-no-grouping-form-at-layer-0.md`.
Associativity makes grouping semantically inert, and with no second infix operator there is no
precedence for parentheses to disambiguate, so a grouping form here would be notation with
nothing behind it. Deferring is safe because adding it later is purely additive: two terminals
and one production, generating only tree shapes the parser already builds. That additivity
holds on one condition, which is a standing constraint on §7 rather than a note about
parentheses — **the IR must discard grouping.** If a node ever records that the user wrote
parentheses, they stop being notation and become data, and adding them changes the IR instead
of extending the grammar.

**SETTLED, lexical and declarative:**

- **Comments** are `#` to end of line, mirroring Python. This is a deliberate divergence from
  TeX, where `%` is the comment character and `#` is the macro parameter character — but the
  notation principle governs mathematical notation, not the lexical furniture around it, and
  `#` carries no competing meaning here since the language has no macros. `//` was rejected as
  visually heavy against this notation, and `%` would be the surprising choice for a reader who
  is not a TeX user, which an Esolang Wiki audience largely will not be.
- **Declarations terminate with `;`.** Both TeX and ISO EBNF are whitespace-insensitive, and
  point-free morphism bodies get long enough to want free line breaking.
- **`_` is not an identifier character.** Subscripts only follow backslash commands, so there is
  no grammatical ambiguity — but a user morphism named `f_1` would read to a human exactly like a
  subscripted primitive, and excluding `_` keeps the character meaning one thing.
- **Object declarations have no bodies.** Objects are atomic names at layer 0, so object equality
  is name identity and the nominal-versus-structural question is deferred to the layer where
  compound objects first exist.
- **One declaration keyword, `morphism`, with an optional body.** A bodiless declaration is a
  generator; a declaration with a body is a derived morphism. A separate `generator` keyword was
  considered and rejected: the distinction is provenance rather than type, a generator *is* a
  morphism (a path of length one), and two keywords would risk implying a sort distinction that
  does not exist.

  Two consequences this spends, recorded here so they are not rediscovered later. First,
  omitting a body is no longer a syntax error — a deleted `= e` silently converts a definition
  into a generator, so the compiler should be able to list the generators it found as a check.
  Second, "declared without a body" now *means* generator, so that syntactic slot is spent: if
  forward declarations are ever wanted — and they will be, if recursion enters by that route —
  they will need a distinct marker rather than the natural spelling.

- **The signature is mandatory whether or not there is a body** — see
  `docs/decisions/0003-signatures-are-mandatory.md`. The body is the declaration's only optional
  element, which is what keeps the bullet above from having a fourth, meaningless shape with
  neither signature nor body.

`\circ` is the only infix operator in the morphism grammar — every other morphism form is
atomic, self-delimiting, or prefix — so precedence does not arise here. Only associativity
does, and §6's associativity law makes the two parse trees denote the same morphism, so the
choice is semantically free. **SETTLED: left-associative**, with the binary IR node kept and
the n-ary alternative rejected so that `L0-CAT-ASSOC` stays testable — see
`docs/decisions/0002-composition-nests-left.md`, which records that the direction itself is
arbitrary and that §6's law is what licenses the choice.

Each nonterminal added here should correspond to exactly one parse function in the C++, named
identically, so the grammar stays checkable against the parser by eye.

---

## 5. Typing rules

**SETTLED** — stated normatively in `docs/spec/judgments.md`, which names the rules
`T-REF`, `T-ID`, `T-COMP` for expressions and `D-OBJ`, `D-GEN`, `D-DEF` for declarations, and
implemented as sema's fourth pass. What follows is the reasoning that got there.

Because the language is point-free, there is no typing context. Judgments are of the form
`f : A \to B` against a fixed global signature, not `\Gamma \vdash f : A \to B`. There is no
variable rule, no substitution, no alpha-equivalence, and no shadowing — and because the
backslash sigil partitions primitives from user identifiers, there is no reserved-word list
either.

Layer 0 needs a rule for signature lookup, a rule for identity, and a rule for composition.

Because the signature is mandatory — `docs/decisions/0003-signatures-are-mandatory.md` — these
rules check rather than infer: every declared name has a type before any body is looked at, so
signature lookup is total and a body is compared against a claim the program already made.

---

## 6. Equational theory

**SETTLED** — three laws, stated below, implemented as `normalize` and `combine` in
`rorke/src/ir/ir.cpp`. They are the entire first normalizer.

| ID | law |
|---|---|
| `L0-CAT-ASSOC` | associativity of `\circ` |
| `L0-CAT-IDL` | left identity |
| `L0-CAT-IDR` | right identity |

Each ID names three things: the equation here, the rewrite rule in the normalizer, and the test
case in §8. `grep -rn L0-CAT-IDL .` should return all three; a law with one hit is a law not
yet implemented, so the TODO list falls out of the convention.

### The statements

Throughout, let `f : A \to B`, `g : B \to C` and `h : C \to D`.

**`L0-CAT-ASSOC`** — both sides are `A \to D`:

```
(h \circ g) \circ f  =  h \circ (g \circ f)
```

**`L0-CAT-IDL`** — both sides are `A \to B`:

```
\id_B \circ f  =  f
```

**`L0-CAT-IDR`** — both sides are `A \to B`:

```
f \circ \id_A  =  f
```

Note which identity each of the last two uses. `\circ` reads right to left, so the identity on
the **left of the operator** is the one on `f`'s *codomain*, and the identity on the right is the
one on its *domain*. The names are about operator position, not about `dom` and `cod`, and that
is the pair most often written backwards.

### These are §1's axioms and nothing more

§6 introduces no mathematics. The three laws are exactly the category axioms from §1 — one
associativity, two unit laws — restated as equations between layer-0 expressions so that they
can be oriented into rewrites.

The list is also **complete**, which is the free-category result §7 leans on: the category
generated by a layer-0 program's declared morphisms is *free* on those generators, and a free
category satisfies no equations beyond the axioms. There is no fourth law to discover. A fourth
law would not be an omission corrected; it would be a different language, because it would
identify morphisms the free category keeps apart.

Nothing in the grammar lets a program *add* an equation, either, which is what makes it safe to
compile these three in rather than interpret a user-supplied theory. If layer-N ever admits
equation declarations, this section stops describing the whole theory and starts describing its
built-in part.

### The side conditions are consequences, not premises

Each equation's two sides are well-typed *together*. If the left-hand side types, §5's rules
give the right-hand side the same signature — composition's domain condition is satisfied on
one side exactly when it is satisfied on the other, and `\id_B \circ f` types only when `B` is
already `f`'s codomain. So the signatures written above are there for the reader; they are not
extra premises the normalizer has to check, and it checks none of them.

The consequence worth stating is that **the theory never relates morphisms in different
hom-sets.** Equality is per-hom-set, by §1's disjointness, and a rewrite can therefore never
change what a morphism's domain or codomain is. That is also the reason
`docs/decisions/0009-identity-nodes-survive-normalization.md` has to exist: `\id_A` and `\id_B`
live in different hom-sets, so no normal form may send them to the same thing.

### From equations to rewrites

An equation is symmetric; a rewrite is not. Each law is oriented left-to-right in the direction
that reduces, and for the two identity laws the direction is obvious — the right-hand side has
strictly fewer nodes. For associativity it is not: both sides have the same size, and
`docs/decisions/0002-composition-nests-left.md` is what fixes the direction, which runs
**right-nested to left-nested**:

| ID | rewrite |
|---|---|
| `L0-CAT-ASSOC` | `h \circ (g \circ f)` → `(h \circ g) \circ f` |
| `L0-CAT-IDL` | `\id_B \circ f` → `f` |
| `L0-CAT-IDR` | `f \circ \id_A` → `f` |

Reversing associativity would be equally valid as mathematics and non-terminating as a rewrite
system, which is 0002's "can be applied in both directions forever". Agreement with the parser
is the other half of the choice: the parser already nests left, so a normalizer that canonicalised
the other way would spend its first pass undoing the parse.

**Where a right-nested tree comes from at all**, given that `\circ` parses left-associatively and
`docs/decisions/0001-no-grouping-form-at-layer-0.md` gives layer 0 no grouping form: from
*unfolding*. A definition whose body is a composite, referenced in the right operand of another
composition, is replaced by that body during lowering, and the result is right-nested. That is
the only route to it at layer 0, and it is therefore the only shape in which `L0-CAT-ASSOC` has
any test content — which is 0002's "a law that holds by representation cannot be tested" seen
from the other end.

### Normal forms and equality

The normalizer applies the three rewrites until none applies. What it lands on is defined by
0009: **either a single identity node, or a left-nested chain of generator references containing
no identity node at all.** §7 states the same invariant and 0009 argues why the identity case
cannot be dropped.

Equality follows: two expressions denote the same morphism exactly when their normal forms are
structurally identical, which is `same_morphism` in `ir.cpp` — `same_tree` composed with
`normalize` on both sides. The two relations are deliberately named apart, because
`\id_B \circ f` and `f` are different trees and the same morphism, and the gap between those two
questions is the whole of this section.

This is what makes layer-0 equality **decidable**: the quotient by the three laws is *computed*,
by normalizing, rather than *searched*, by looking for a chain of rewrites between two terms.

### What this section does not settle

**Canonicity is tested, not proved.** The claim that every morphism has exactly *one* normal
form — without which equality-by-comparison is unsound — has no proof written down anywhere.
Termination is argued, and structurally: `combine` recurses on the shape of its right argument
only. Confluence is not, and the current evidence is §8's cases. For a system this small that is
a reasonable place to stop, but it is a gap and not an omission.

**Nothing about later layers.** Layer 1's `\langle f , g \rangle` brings its own equations, and
those will not be a superset of these three in any useful sense: morphisms stop being paths, so
the free-category argument above stops applying and the normal form has to be redesigned rather
than extended.

**Nothing about cost.** `normalize` rebuilds rather than rewrites in place, and
`same_morphism` normalizes both arguments on every call with no caching. Both are deliberate and
both are recorded at their declarations in `ir.hpp`; neither is a claim that the choices would
survive a larger program.

**No surface syntax for equality.** A program cannot ask whether two morphisms are equal, so
`same_morphism` currently has no caller inside the compiler. The first feature that needs it is
diagram commutativity, which is a later layer's question.

---

## 7. IR representation

**SETTLED** — the node definitions are in `rorke/src/ir/ir.hpp`: three nodes, `Generator`, `Id`
and `Compose`, wrapped in a `Morph` whose variant is closed. Lowering is `lower` and
`lower_program` in `ir/ir.cpp`, the dump format is `ir/print.hpp`, and the cases are under
`tests/ir`. What follows is the reasoning that got there.

**SETTLED: the IR is a tree, not a flat sequence.** Composition is a binary node; identity is a
node; a generator reference is a leaf. The alternative was to represent a layer-0 morphism
directly as its path — a vector of generator handles, with the empty vector as identity — which
is what the free-category result says a layer-0 morphism *is*. That was rejected because layer 1
introduces `\langle f , g \rangle`, which branches: morphisms stop being paths, and the
sequence representation would have to be thrown away within a layer.

**What this costs, stated plainly.** In the sequence representation all three layer-0 laws are
absorbed by the data structure — associativity is invisible because a flat sequence has no
nesting, and the identity laws are automatic because concatenating an empty sequence does
nothing — so layer 0 would need no rewrite pass at all. With a tree, that freebie is gone:
`L0-CAT-ASSOC`, `L0-CAT-IDL` and `L0-CAT-IDR` must each be implemented as actual rewrites. The
trade is a real normalization pass now against not rewriting the IR at layer 1.

So the free-category result moves from being the representation to being **the invariant the
normalizer establishes**: every layer-0 morphism has a normal form that is **either a single
identity node, or a left-nested chain of generator references containing no identity node at
all**; two morphisms are equal exactly when their normal forms match, and that is decidable.

The identity case cannot be dropped to make that sentence shorter, which an earlier draft of
this paragraph did. `\id_A` and `\id_B` contain no generator references, so a normal form
admitting only chains sends both to the empty chain and makes them equal — and they are not
equal, since they are not even in the same hom-set. Nor can the empty chain be rescued by
reading an object off the enclosing signature: a rewrite can produce an empty *subtree*, which
has no signature of its own to read. So `Id` survives normalization as a node, and the
normalizer deletes it only where `L0-CAT-IDL` or `L0-CAT-IDR` has something to delete it
*against*. Recorded as `docs/decisions/0009-identity-nodes-survive-normalization.md`, which also
sets out why annotating an empty chain with its object is not the way out.

Left-nested is the natural canonical shape given that `\circ` parses left-associatively, which
`docs/decisions/0002-composition-nests-left.md` records — and 0002 names this very paragraph as
what it affects, since the parser's choice of nesting and the normalizer's choice
of canonical form have to be the same choice or the normalizer spends its first pass undoing
the parser's.

**SETTLED: switches over node kinds are exhaustive, with no `default:` case.** Adding a node at
a later layer then produces a compiler error at every site that must handle it, rather than a
silent fallthrough discovered several phases downstream. This is the main mitigation for the
fact that adding an AST or IR node touches every existing tree walker.

The invariant worth stating up front: if an IR node exists, its domain and codomain are already
known. Nothing unchecked reaches this layer. "Known" means *derivable* — walk to the leaves and
read the declarations — and deliberately not *stored*: a cached signature would be the only
thing in the tree able to contradict the tree, and every rewrite in §6 would have to maintain
it. `ir.hpp` records that choice at `Compose`.

---

## 8. Test obligations

**TODO.** One test per law in §6, named by law ID.

Layer 0 alone is already a checkable and normalizable language — objects, opaque declared
morphisms, identity, composition. It cannot *run* anything, since no values exist until points
enter the language, but it can be type-checked, and `\id \circ f` reducing to `f` is an
observable result. That makes layer 0 a complete first milestone, not just scaffolding.
