#pragma once

#include <memory>
#include <utility>
#include <variant>
#include <vector>

#include "ast/ast.hpp"

// ===========================================================================
//  The layer-0 IR - from what was written to what it means
// ===========================================================================
//  §7's IR is the form every later phase consumes: §6's equational theory
//  rewrites it, and anything that eventually evaluates or emits code reads it.
//  It exists because the AST answers a different question. The AST is a record
//  of WHAT THE USER WROTE - names with spans, one node per piece of syntax,
//  definitions still folded up behind the names that stand for them. The IR is
//  a record of WHAT A MORPHISM IS.
//
//  Three differences follow from that, and they are the whole design:
//
//    NAMES ARE GONE. Every node holds a resolved const ast::*Decl*, never an
//    ObjectRef or a MorphRef. Lowering is the last phase that could fail to
//    find a name, and it does not: it runs only on a program check() has
//    already accepted, so every lookup succeeds by precondition.
//
//    DEFINITIONS ARE UNFOLDED. A reference to a morphism WITH a body is
//    replaced by that body, recursively. What survives as a leaf is a
//    generator - a body-less declaration, which 0003 guarantees still has a
//    signature - because those are the only morphisms layer 0 leaves
//    undefined and so the only ones that cannot be reduced further.
//
//    IT IS REWRITABLE. The AST is immutable, because it has to keep agreeing
//    with the file on disk for a diagnostic to point at the right span. The IR
//    has no such duty, so §6's laws can rewrite it in place.
//
//  WELL-TYPED BY CONSTRUCTION. Nothing below records a domain or a codomain,
//  and nothing below can be built with ends that do not meet, because pass 4
//  has already rejected every program where they do not. A signature is
//  therefore DERIVABLE from any node - walk to its leaves and read the
//  declarations - and is deliberately not CACHED in one; see Compose.
//
//  NO SOURCE LOCATIONS, bought by the same precondition: this phase cannot
//  produce a diagnostic, so there is nothing to anchor. A node also no longer
//  corresponds to one place in the file, since unfolding copies a body into
//  every reference and one Generator may stand for a declaration named on nine
//  lines. If a later phase ever needs to report something about the IR, that
//  ambiguity is the problem to solve first, and it is not solved by bolting a
//  span onto a node that has several.
// ===========================================================================

// Forward-declared rather than included: lower takes a SymbolTable by
// reference, so nothing in this file needs the class to be complete. The
// include would otherwise reach every consumer of the IR - a normalizer that
// only rewrites nodes has no business depending on sema.
namespace rorke::sema { class SymbolTable; }

namespace rorke::ir {

  // An irreducible morphism: a declaration 0003 gave a signature and no body.
  // The leaf of every normal form, and the one thing in the IR whose meaning
  // the language does not itself supply.
  //
  // INVARIANT: decl is non-null, and decl->body is empty. Guaranteed by
  // CONSTRUCTION rather than asserted - lowering produces a Generator only in
  // the branch where the body is absent, so a Generator standing for a defined
  // morphism is unreachable rather than merely unexpected.
  struct Generator {

    const ast::MorphismDecl* decl;

  };

  // `\id_A`, which is a leaf too but is not a generator.
  //
  // A SEPARATE NODE rather than a kind of Generator, because the two differ in
  // everything but shape. An identity is indexed by an OBJECT, so there is no
  // MorphismDecl for it to point at; it comes from §1 rather than from the
  // program; and §6's L0-CAT-IDL/IDR give it rewriting behaviour no generator
  // has - it is precisely the node a normalizer deletes.
  //
  // INVARIANT: obj is non-null.
  struct Id {

    const ast::ObjectDecl* obj;

  };

  // Declared here and defined below so that Compose has something to name.
  //
  // This is also why Morph is a class type and not a `using` alias for the
  // variant: an alias cannot be forward-declared, so Compose would have
  // nothing to point at and the recursion could not be broken.
  struct Morph;

  // `g \circ f`, read right to left - rhs is the morphism that runs first.
  //
  // OWNS ITS OPERANDS. unique_ptr rather than Morph by value because a struct
  // cannot contain itself; unique_ptr rather than a borrowed pointer because
  // an IR node's operands are NEW nodes that lowering built, with no
  // longer-lived structure holding them. The consequence is that Morph is
  // move-only, which is why lower returns by value and why nothing here is
  // copied.
  //
  // NO SIGNATURE FIELD, deliberately. Caching the ends in the node would make
  // every §6 rewrite responsible for keeping two representations in agreement,
  // and a rewrite that got it wrong would be SILENT, because the cache is the
  // only thing that could contradict the tree. A signature derived on demand
  // cannot go stale. If a later layer makes that walk expensive enough to
  // matter, the answer is a side table keyed by node, not a field here.
  struct Compose {

    std::unique_ptr<Morph> lhs,rhs;

  };

  // Any layer-0 morphism, and the IR's single currency: a function that takes
  // or returns "a morphism" takes or returns this.
  //
  // A WRAPPER AROUND the variant rather than the variant itself, for the
  // forward-declaration reason above. The cost is the `.alt` member, paid at
  // every use: a visit reads std::visit(vis, m.alt), and a construction has to
  // wrap - Morph{Generator{decl}}, not Generator{decl}, because reaching Morph
  // from Generator needs the variant's converting constructor AND the
  // aggregate initialization of Morph, which is one user-defined conversion
  // too many.
  //
  // THE SET IS CLOSED, as in ast.hpp and for the same reason (0004): a fourth
  // node at a later layer becomes a compile error in every visitor that has
  // not been extended, instead of a case silently skipped.
  //
  // NORMAL FORM - the shape §6 decides equality on - is a Morph that is either
  // a single Id or a left-nested chain of Generators containing no Id at all.
  // The Id case cannot be dropped to simplify the statement: `\id_A` and
  // `\id_B` contain no generators, so a normal form admitting only chains
  // would send both to the empty chain and declare them equal. 0009 records
  // the argument, and why annotating the chain with its object is not the way
  // out - it is the cached signature Compose turns down above.
  struct Morph {

    std::variant<Generator, Id, Compose> alt;

  };

  // Named so the type is spelled once. lower_program returns it, the printer
  // takes it, and a normalizer will rewrite it; without an alias that is three
  // copies of a declaration that must all be kept in step. The same reason
  // symbol_table.hpp names its two map types.
  //
  // A PAIR RATHER THAN A NAMED STRUCT, for now. The cost is .first/.second at
  // every use site where .decl/.morph would read better, and the moment to pay
  // for the struct is when a third field appears - a cached normal form, say -
  // because at that point the positions stop being self-describing.
  using LoweredProgram =
      std::vector<std::pair<const ast::MorphismDecl*, Morph>>;

  // Builds the IR for one morphism expression, unfolding every definition it
  // names.
  //
  // TWO PRECONDITIONS, neither checked:
  //
  //   `expr` belongs to a program Checker::check() ACCEPTED, and `table` is
  //   the table that call returned for THAT program. Every lookup below is
  //   then a hit. A table built from a different program misses instead, and
  //   the resulting null is dereferenced rather than reported - there is no
  //   diagnostic machinery in this phase to report it with.
  //
  //   The declaration graph is acyclic, which is pass 3's guarantee. Unfolding
  //   recurses through bodies, so `morphism f : A \to A = f;` is unbounded
  //   recursion here. A stack overflow in this function is the exact failure
  //   0008 was written to make unreachable.
  //
  // Returns by value; see Compose for why nothing here can be copied.
  Morph lower(const ast::MorphExpr& expr, const sema::SymbolTable& table);

  // The IR for every DEFINED morphism in a checked program, in source order.
  //
  // Each entry pairs a declaration with its lowered body. The declaration is
  // what makes an entry identifiable, and it is the IR's existing currency -
  // Generator holds one too - so it is also the only route back to a name and
  // a span if a later phase ever needs to say something about a morphism.
  //
  // GENERATORS GET NO ENTRY. A body-less declaration has nothing to unfold,
  // and its IR is the single node Morph{Generator{decl}}, which any consumer
  // can build for itself from a pointer it already holds. An entry would carry
  // no information and would have to be filtered back out by everything that
  // walks the result.
  //
  // SOURCE ORDER, read off program.decls rather than the table's morphisms(),
  // which iterates by name. Both orders are reproducible, so this is not about
  // determinism - it is so that a dump of the IR reads in the same order as
  // the file beside it. Pass 3 takes the same decision for the same reason.
  //
  // NOT AN OPTIONAL, unlike tokenize, parse_program and check. Each of those
  // returns its product or nothing because each of them can fail. Lowering
  // cannot: its precondition is a program check() accepted, so there is no
  // diagnostic it could issue and nothing for a caller to branch on. The
  // broken pattern is the signal that this phase translates rather than
  // checks.
  //
  // Inherits both of lower's preconditions above. The result is move-only,
  // for the reason given on Compose.
  LoweredProgram lower_program(const ast::Program& program,
                               const sema::SymbolTable& table);

  
  // The normal form of `ism` - §6's three laws applied until none of them
  // applies again.
  //
  // What a normal form IS, per 0009: either a single `Id` node, or a
  // left-nested chain of `Generator` nodes containing no `Id` at all. Written
  // as a grammar, with `rhs` never a `Compose` and `lhs` never an `Id`:
  //
  //     NF    ::= Id | Chain
  //     Chain ::= Generator | Compose{ lhs = Chain, rhs = Generator }
  //
  // TOTAL, with no precondition and no failure mode. Unlike lower this needs
  // no symbol table: every declaration it touches is already a pointer in the
  // tree, and it only copies them.
  //
  // REBUILDS RATHER THAN REWRITES. Takes a const reference and returns a new
  // tree, so the un-normalized form outlives the call and one run can dump
  // both. In-place rewriting is available in principle - §7 records that the
  // IR has no duty to keep agreeing with the file, which is what made it
  // rewritable - and is not worth the aliasing questions at this scale.
  //
  // The INVARIANT to hold any change to this function against: read the
  // generators of a normal form left to right and you get a sequence, and that
  // sequence IS the morphism in the free-category sense. Normalization may
  // delete `Id` nodes and re-associate; a rewrite that reorders, drops or
  // duplicates a generator is wrong whatever the goldens say.
  //
  // Termination is argued at combine, not here: this function recurses on the
  // structure of its argument and nothing else.
  Morph normalize(const Morph& ism);

  // The normal form of `l \circ r`, GIVEN that both are already normal. All
  // three of §6's laws live here, as branches:
  //
  //     L0-CAT-IDL    l is an Id          ->  r
  //     L0-CAT-IDR    r is an Id          ->  l
  //     L0-CAT-ASSOC  r is a Compose      ->  re-associate toward left-nesting
  //     (base case)   r is a Generator    ->  build the node
  //
  // PRECONDITION: both arguments are in normal form. Not checked. It is what
  // makes those four branches exhaustive, and what makes the result normal -
  // `r` being normal is why `r.rhs` is known to be a lone generator in the
  // associativity branch. `normalize` is the only caller and satisfies it by
  // normalizing children before combining them.
  //
  // BOTH BY VALUE, because the job is to take `Compose` nodes apart and
  // reassemble them, and a `unique_ptr` cannot be moved out of a const tree.
  // The caller's trees are consumed.
  //
  // TERMINATES BY STRUCTURAL RECURSION ON `r`, whose left subtree is the only
  // thing ever passed recursively. There is no fixpoint iteration and no
  // measure to argue about, which matters because 0002 names associativity as
  // the one law that "can be applied in both directions forever" - that hazard
  // is avoided here rather than mitigated, since the only direction this shape
  // can express is right-nested to left-nested.
  Morph combine(Morph l, Morph r);

  // Structural identity: the same shape holding the same declarations.
  //
  // NOT MORPHISM EQUALITY, and the name says so deliberately. `f \circ \id_A`
  // and `f` are different trees and the same morphism, so a function called
  // `equal` - or worse, an `operator==` - would read as the question below and
  // answer this one instead, at exactly the call sites where the difference
  // matters. The gap between the two is the normalizer.
  //
  // TOTAL, with no precondition. It is defined on any two Morphs, normal or
  // not, which is what makes it usable on what `lower` produced before any
  // rewriting has happened.
  //
  // Compares POINTERS, not names: by 0005 a name denotes a declaration, and
  // two declarations cannot share a name within one namespace, so pointer
  // identity is both the correct test and the cheap one.
  bool same_tree(const Morph& a, const Morph& b);

  // §6's equality: do these two expressions denote the same morphism?
  //
  // This is the relation the equational theory defines, and the one §6 claims
  // is decidable. It is decidable because normalization is canonical - every
  // morphism has exactly one normal form - so the quotient by the three laws
  // is computed rather than searched. 0009 is why that claim needs the
  // identity case in the normal form to survive.
  //
  // NORMALIZES BOTH ARGUMENTS ON EVERY CALL, and nothing is cached. A caller
  // comparing one morphism against many should normalize once and use
  // same_tree directly; this exists for the case where the two expressions are
  // what is in hand.
  bool same_morphism(const Morph& a, const Morph& b);
}
