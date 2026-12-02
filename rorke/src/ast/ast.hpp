#pragma once

#include <memory>
#include <optional>
#include <string_view>
#include <variant>
#include <vector>

#include "support/source_location.hpp"

// ===========================================================================
//  The abstract syntax tree - the shape the parser hands upward
// ===========================================================================
//  One node type per production of docs/spec/grammar.md, with three deliberate
//  departures from that one-to-one mapping. The first two adjust the count of
//  nodes a production yields; the third adds a node no production asks for.
//
//    - `name` gets NO node. It expands to a single identifier token, so a node
//      would be a wrapper around a string_view with nothing else in it; the
//      nodes that DEFINE a name hold the view directly.
//
//    - `atomic morphism` gets TWO, MorphRef and IdMorph, rather than one node
//      with a discriminator. The two alternatives are checked by two different
//      rules in notes/L0-00-category.md §5 - signature lookup versus identity -
//      so nothing downstream ever wants to treat them uniformly.
//
//    - ObjectRef exists although no `object reference` production does. The
//      grammar cannot distinguish a name that denotes an object from one that
//      denotes a morphism: both are `name`, and which namespace resolves a
//      given occurrence is fixed by the position it appears in, not by its
//      spelling. The tree records that distinction in the TYPE, so an object
//      use cannot be handed to the morphism resolver by mistake.
//
//  The nodes therefore sort into four kinds, which is a more useful division
//  than the production they came from:
//
//    definitions   ObjectDecl, MorphismDecl   introduce a name
//    references    ObjectRef, MorphRef        use a name declared elsewhere
//    constructors  IdMorph                    build a morphism out of nothing
//                                             but an object - no table has an
//                                             entry for `\id_{A}`, and no
//                                             program has to declare it
//    composites    Compose, MorphExpr         combine the above
//
//  There are exactly two reference kinds because layer 0 has exactly two
//  namespaces. A layer that adds a third - layer 5's natural transformations,
//  whose components are written `\eta_A` - adds a third reference type rather
//  than a special case inside an existing one.
//
//  A NODE'S C++ TYPE IS ITS TAG. No node carries a kind field, because the
//  type system is already a perfectly good tag and a second one can disagree
//  with it. Where a node could be any of several things - a morphism
//  expression - the choice is a std::variant, and the discrimination is
//  std::visit. See decisions/0004-morphism-expressions-are-a-closed-variant.md
//  for why that is closed rather than a virtual base class.
//
//  LIFETIME. Every string_view below aliases the source buffer, the same
//  buffer Token::text points into. The tree is therefore NOT self-contained:
//  it may not outlive the std::string that main() read the file into, and no
//  node may be serialised by copying its views. The names are not copied
//  because name resolution compares and hashes them far more often than it
//  stores them, and the buffer outlives every phase that cares.
//
//  SPANS. Every NAME in the tree carries the span of its own occurrence - the
//  text a diagnostic about that name should underline. No node spans its
//  children and no node repeats a child's location, so a span is never
//  ambiguous about which node produced it. Note that this is a rule about
//  names, not about nodes: a node holding one name has a `loc` beside it, a
//  node holding several reaches them through its reference fields, and IdMorph
//  has no `loc` at all because its only span is the one inside its ObjectRef.
//  0004 states the invariant per node for the expression forms.
// ===========================================================================

namespace rorke::ast {

  // --- Definitions ----------------------------------------------------------

  // `object A ;` - introduces an object name into the category.
  //
  // The keyword, the semicolon and the signature's absence are all facts about
  // the syntax that this node has already finished with: once parsed, an object
  // declaration IS its name, so there is nothing else to store.
  struct ObjectDecl {

    // The declared name. This node is the DEFINITION of that name, so this is
    // the view that name resolution inserts into the object table, and the span
    // a later "object A redeclared" points at.
    //
    // A plain view rather than an ObjectRef: a definition is not a reference,
    // and typing it as one would let a declaration be passed to the code that
    // looks names UP, which is the opposite direction.
    std::string_view name;

    // The declared name's span - not the keyword's, and not the whole
    // declaration's. The keyword is the same six characters in every object
    // declaration and so underlining it distinguishes nothing.
    SourceLocation loc;

  };

  // --- References -----------------------------------------------------------

  // An object name used where an already-declared object is expected: the
  // domain and codomain of a signature, and the subscript of an identity.
  //
  // Three facts hold at every one of those positions, and together they are the
  // reason this is a type rather than a loose pair of fields. The name must
  // already have been declared, so resolution can fail; the failure underlines
  // the name itself, so the span has to travel with it; and the lookup goes to
  // the OBJECT table, which is the one thing a bare string_view cannot record.
  // Bundling the view with its span also means a node holding several object
  // uses cannot keep the names and the spans in correspondence by convention
  // and then get it wrong - there is nothing to keep in correspondence.
  //
  // Not shared with MorphRef despite the identical layout. See the note above
  // the expression section.
  struct ObjectRef {

    // The referenced name, resolved in the OBJECT table.
    std::string_view name;

    // This occurrence's span: what "no such object A" underlines. Each use of
    // an object gets its own, so two mentions of `A` in one signature are two
    // ObjectRefs with two spans rather than one shared location.
    SourceLocation loc;

  };

  // --- Morphism expressions -------------------------------------------------
  //
  // ObjectRef and MorphRef hold the same two fields and are deliberately NOT
  // the same type, nor two states of one type. A view into the source carries
  // no evidence of which namespace resolves it, so a shared type would make a
  // resolution mistake a silent one: the object resolver would accept a
  // morphism name and report "no such object f" about a morphism that exists.
  // Distinct types move that mistake to compile time, which is the whole
  // reason either type exists.

  // A bare name used as a morphism: the `f` in `morphism h : A \to B = f;`.
  //
  // A USE, never a definition - the name must already have been declared by
  // some `morphism` declaration, and §5's first rule is the lookup that finds
  // its signature. Nothing is known about this morphism here but its spelling.
  struct MorphRef {

    // The referenced name, resolved in the MORPHISM table.
    std::string_view name;

    // This occurrence's span: what "no such morphism f" underlines.
    SourceLocation loc;

  };

  // `\id_{A}` - the identity morphism on an object.
  //
  // `\id` alone names a family rather than a morphism, which is why the
  // subscript is mandatory in the grammar rather than inferred. By the time a
  // node exists the index is present and well formed: a missing or unbraced
  // subscript is a parse error reported from the offending TOKEN, never from a
  // half-built node, so this type has no invalid state to represent.
  //
  // A CONSTRUCTOR rather than a reference, which is why it is its own node and
  // not a kind of MorphRef. It names no morphism: no table has an entry for
  // `\id_{A}`, nothing in the program declares it, and §5's identity rule
  // produces its signature A \to A out of the object alone. Layer 1's product
  // projections will be constructors too, and will join this node's category
  // rather than the references above.
  struct IdMorph {

    // The subscript's object. The ONE field: there is no `loc` beside it,
    // because every span this node could want is the object's own, and
    // duplicating it here would create two places to keep right.
    ObjectRef object;
  };

  // Declared before Compose so that Compose may hold pointers to it, and
  // defined after Compose because its variant needs every alternative complete.
  // That makes the order below the only one that compiles: atoms, this
  // declaration, Compose, then MorphExpr. A later layer adding an alternative
  // inserts its struct ABOVE the variant, not below it.
  struct MorphExpr;

  // `f \circ g` - composition, in mathematical order: g runs FIRST.
  //
  // So the two sides are not symmetric, and the asymmetry is the whole content
  // of §5's composition rule: rhs's CODOMAIN must equal lhs's DOMAIN, and the
  // result's signature takes its domain from rhs and its codomain from lhs. The
  // fields are lhs/rhs - positional, naming where the operand sits in the text -
  // rather than inner/outer or first/second, because a name that encodes the
  // order of application would have to be read against this comment anyway, and
  // one of the two spellings would always look backwards to someone.
  //
  // Composition nests LEFT: `f \circ g \circ h` is `(f \circ g) \circ h`. See
  // decisions/0002. The tree therefore records an association that the
  // mathematics says is irrelevant - associativity is a law to be checked
  // (L0-CAT-ASSOC), not a property this representation has for free.
  //
  // The children are unique_ptr because a variant alternative cannot contain
  // the variant by value; indirection somewhere is unavoidable. The cost is
  // that the whole tree is move-only and every construction goes through
  // make_unique. The benefit is that Compose's size is fixed - two pointers and
  // a SourceLocation - whatever MorphExpr turns out to be.
  struct Compose {

    std::unique_ptr<MorphExpr> lhs, rhs;

    // The `\circ` operator's own span. It is the one span in this node that
    // belongs to no child, and it cannot be synthesised from the children:
    // SourceLocation describes a run within a single line, so the extent from
    // lhs's first token to rhs's last is not always expressible, and reaching
    // either child's span at all would mean a visit and a recursion.
    SourceLocation loc;

  };

  // Any morphism expression - the sum of the three forms above.
  //
  // A CLOSED set, by design. Each layer that adds a notation adds an
  // alternative here, which is a central edit per layer, and in exchange every
  // existing walker stops compiling until it handles the new form. An open
  // hierarchy would let a new node slip past a walker that silently mishandles
  // it, and silence is the failure mode this language can least afford.
  //
  // Visitors spell out one branch per alternative, even where two branches have
  // identical bodies. A generic `[](auto&)` branch compiles against anything and
  // so throws away the exhaustiveness that is the entire reason for the variant.
  //
  // A struct wrapping the variant rather than an alias for it, so that
  // MorphExpr is a distinct type that can be forward-declared - which is what
  // makes the recursion above possible.
  struct MorphExpr {

    std::variant<MorphRef, IdMorph, Compose> alt;

  };

  // --- Definitions, continued -----------------------------------------------
  //
  // MorphismDecl belongs beside ObjectDecl and cannot be written there. It
  // stores its body as an optional<MorphExpr>, by value, so MorphExpr must be
  // COMPLETE at this point - which it only becomes after the whole expression
  // section above. Holding the body as a unique_ptr instead would let the two
  // declarations sit together, at the price described at `body` below. The
  // split is a consequence of that one choice and of nothing else.

  // `morphism f : A \to B = g \circ h ;` - introduces a morphism name, states
  // its signature, and optionally gives it a definition.
  //
  // The only production at layer 0 with an optional element, and the only node
  // that holds names from both namespaces at once: `name` is a morphism, both
  // ObjectRefs are objects. That mix is why they are differently typed - the
  // three could otherwise be passed to each other's resolvers.
  //
  // The signature is mandatory whether or not a body follows (decisions/0003),
  // and that is what makes §5's rules CHECK rather than infer: signature lookup
  // is total, and a body is compared against a claim the program has already
  // made rather than being used to discover one.
  struct MorphismDecl {

    // The declared name - the DEFINITION, inserted into the morphism table.
    // A plain view for the same reason ObjectDecl::name is one.
    std::string_view name;

    // The declared name's span, not the keyword's and not the signature's.
    SourceLocation loc;

    // The signature's two objects. Both are uses, so both are resolved in the
    // object table and both carry their own span: `morphism f : A \to B;` with
    // neither object declared is two diagnostics, underlining `A` and `B`
    // separately.
    //
    // Declared in SOURCE ORDER - domain first, as `A \to B` is written - and
    // not in any order the typing rules would prefer. The two fields share a
    // type, so an aggregate initializer that transposes them compiles silently
    // and yields a signature pointing the wrong way; matching the order a
    // reader of the source sees is the only defence a same-typed pair has.
    ObjectRef dom, cod;

    // The body, absent in a declaration that stops at its signature.
    //
    // Absence is LEGAL and ordinary, not a degenerate case: a bodyless
    // declaration is a generator, a morphism asserted to exist with no
    // definition to check (notes §4). optional rather than a null unique_ptr
    // says exactly that - a null pointer cannot distinguish "this declaration
    // has no body" from "something forgot to fill this in", while nullopt has
    // only the first reading. The cost is the one above this struct: storing a
    // MorphExpr by value forces this node below the expression section.
    std::optional<MorphExpr> body;

  };

  // --- The whole translation unit ------------------------------------------

  // One top-level item: whichever of the two things a file may declare.
  //
  // The alternatives are exactly what the grammar admits at top level, which is
  // narrower than "any node". `A;` is not a program - a bare object name
  // declares nothing - and neither is `f \circ g;`, an expression with no
  // declaration around it, so no name to attach to and, by 0003, no signature
  // to check against. Admitting either here would let this type represent files
  // the parser can never produce, which is the failure a node-per-production
  // tree exists to prevent.
  //
  // An ALIAS rather than a struct wrapping the variant, which is the opposite
  // of the choice MorphExpr made. The asymmetry has a reason: MorphExpr had to
  // be a distinct nominal type so it could be forward-declared for Compose's
  // recursion, and nothing points at a Decl. Being an alias, std::visit applies
  // to it directly and a declaration converts implicitly on the way into the
  // vector below.
  //
  // Named so that the full spelling appears once. The parser's return type,
  // every visitor over a top-level item and every loop variable say `Decl`, so
  // the per-layer edit when a third declaration form arrives is this line and
  // the visitors the compiler then rejects - not wherever the spelling leaked.
  using Decl = std::variant<ObjectDecl, MorphismDecl>;

  // A whole source file: its declarations, in the order they were written.
  //
  // A VECTOR, because the production is a repetition and not a recursion:
  //
  //     program = { object declaration | morphism declaration },
  //               ? end of input ? ;
  //
  // A right-recursive spelling would accept the same files - that equivalence
  // is the one decisions/0002 turns on for composition - but it would imply a
  // cons list, and here there is no associativity question to settle, because
  // nothing about one declaration depends structurally on the next. Three
  // consequences follow and all three favour the sequence: one allocation
  // rather than one per declaration; a size and random access, which the type
  // checker wants because it makes two passes, collecting declared names before
  // resolving any body; and ITERATION BY LOOP, never by recursion. That last
  // one is not a preference. A cons list's traversal depth is the program's
  // length, so a few thousand declarations would overflow the stack, where
  // Compose's recursion is bounded by nesting a human actually typed.
  //
  // ORDER IS PRESERVED AND MEANS NOTHING - decisions/0006. Declared-before-use
  // is not a rule of this language: resolution collects every declared name
  // before resolving any reference, so a signature may name an object from
  // further down the file and a body a morphism from further down. A category
  // is a collection, not a sequence, and there is no "earlier" in it to appeal
  // to. The order is kept only so diagnostics come out in source order, and
  // nothing may come to depend on it - 0006 records that imposing an order
  // later would break programs that compile today, so this is one of the few
  // commitments at layer 0 with no retreat behind it.
  //
  // ONE FIELD, and no `loc`. The production's other element, `? end of input
  // ?`, is a condition on where parsing stops rather than anything to store,
  // and the file as a whole has no span to hold: SourceLocation describes a run
  // within a single line. A diagnostic about the program as such - an empty
  // file, were that ever an error, which notes §1 says it is not - would have
  // nothing to underline anyway.
  struct Program {

    std::vector<Decl> decls;

  };

}
