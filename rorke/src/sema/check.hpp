#pragma once

#include <optional>
#include <string>
#include <vector>

#include "ast/ast.hpp"
#include "sema/symbol_table.hpp"
#include "support/diagnostic.hpp"
#include "support/source_location.hpp"

// ===========================================================================
//  Semantic analysis - from well-formed to well-typed
// ===========================================================================
//  A parsed Program is well-FORMED: the parser proved the file matches the
//  grammar. It is not yet well-DEFINED, because the grammar cannot express any
//  of the following, all of which are about names rather than shapes:
//
//      object A;  object A;            a name declared twice
//      morphism f : A \to B;          a signature naming no such object
//      morphism f : A \to A = f;      a definition that never bottoms out
//      morphism f : A \to B = \id_A;  a body that is not what it claims to be
//
//  Checker finds all four, and after a successful check() there is nothing
//  left to check: the program is well-defined AND well-typed, which is what
//  §7's IR representation assumes when it says every node's domain and
//  codomain are already known. §5's three typing rules - signature lookup,
//  identity, composition - are pass 4 below.
//
//  FOUR PASSES, in this order, each running unconditionally:
//
//    1. collect_declarations  fills the table; reports redeclarations
//    2. resolve_declarations  checks that every NAME USED is declared
//    3. check_acyclic         checks that no definition depends on itself
//    4. check_types           checks that every composite's ends meet, and
//                             that each body has the signature it claims
//
//  Pass 1 and pass 2 are separate because 0006 gives declaration order no
//  meaning - `morphism f : A \to B;` may legally precede `object A;` - so no
//  single traversal can both build the table and resolve against it. The
//  table must be complete before the first lookup happens.
//
//  NOTHING SHORT-CIRCUITS. An error in one pass never suppresses a later one,
//  and no pass stops at its first failure. That is affordable because nothing
//  here cascades: a redeclaration leaves the first declaration in the table so
//  every reference still resolves as written, and an unresolved reference is
//  simply a leaf to both later walks. The payoff is that one compile reports
//  every redeclaration, every undeclared name, every cycle and every type
//  error, instead of revealing them one recompile at a time.
//
//  Pass 4 makes the strongest version of that claim. 0003 makes signatures
//  mandatory, so the type of a reference is read from the referent's
//  DECLARATION and never from its body - pass 4's declaration graph has no
//  edges at all, every declaration is typed in isolation, and one ill-typed
//  body cannot perturb another.
//
//  WITHIN a single expression, by contrast, suppression is deliberate. Once a
//  subexpression fails to type there is no signature to hand upward, so the
//  enclosing composition and the final comparison against the declaration
//  both stay silent. An absent signature means "a diagnostic has already been
//  issued for this subtree", never "look again" - which is what keeps
//  `k \circ (g \circ f)` with one bad join down to one diagnostic. 0010
//  records both of this pass's reporting commitments and what they cost.
//
//  DIAGNOSTIC ORDER IS PASS ORDER, not source order. Each pass is internally
//  in source order, but all redeclarations precede all undeclared names, which
//  precede all cycles, which precede all type errors - so a file with a cycle
//  on line 2 and a typo on line 9 reports line 9 first. This cannot be fixed
//  by sorting afterwards:
//  diagnostic.hpp makes a Note belong to the diagnostic before it, and nothing
//  in Diagnostic records WHICH error a note belongs to, so any sort would have
//  to move error-plus-note groups as units and has no way to identify them.
//  Pass-grouped order is therefore the contract, and the goldens encode it.
//
//  Every message this phase produces is lowercase, has no trailing newline and
//  no final period - print_diagnostics supplies the line break and the
//  location prefix. A trailing \n here puts a blank line after every
//  diagnostic.
// ===========================================================================

namespace rorke::sema {

  class Checker {

    // The tree being checked, BY REFERENCE. Not by value: Program holds
    // Compose nodes, which hold unique_ptr, so the whole tree is move-only and
    // a copy would not compile. Not by value even if it could - the table
    // below stores pointers INTO this program, so a private copy would mean
    // the table described a tree nobody else can see.
    //
    // A reference member has two consequences worth knowing. It forces the
    // constructor, since a reference cannot be left uninitialised, and it
    // makes Checker non-assignable. Neither matters: a Checker is built, run
    // once and discarded.
    const ast::Program& program;

    // Filled by pass 1, consulted by passes 2 and 3, and MOVED OUT by check()
    // on success. After a successful check() this member is empty and the
    // Checker must not be reused - which is also why check() is not const and
    // why there is no second call path.
    SymbolTable table;

    // Appended to by error() and note(), in the order problems are found.
    // APPEND-ONLY and never reordered, because a Note belongs to whichever
    // diagnostic precedes it; see the ordering paragraph above.
    std::vector<Diagnostic> diagnostics;

    // The five tree walks, declared here and DEFINED IN THE SOURCE. Each is a
    // std::visit visitor over a closed AST variant, which is what makes a new
    // declaration or expression form at a later layer a compile error in this
    // file rather than a form silently skipped (0004).
    //
    // They are nested rather than file-local structs in check.cpp because
    // their branches need this class's privates - the table, the diagnostic
    // list, and the error()/note() helpers. A nested class is a member and so
    // has member access rights, which is what keeps diagnostic construction
    // inside error()/note() instead of spelled out in every branch.
    //
    // Declaring them without defining them is deliberate: the definitions,
    // CycleWalk's own nested ExprVisitor, and TypeWalk's Signature and
    // ExprVisitor, never appear in this header, so nothing outside check.cpp
    // can name or depend on them.
    struct DeclCollector;   // pass 1, over Decl
    struct DeclResolver;    // pass 2, over Decl
    struct ExprResolver;    // pass 2, over MorphExpr - recursive
    struct CycleWalk;       // pass 3; also holds the pass's own state
    struct TypeWalk;        // pass 4; owns Signature and its own ExprVisitor

  public:

    // Borrows `program` for the Checker's whole lifetime. The program - and
    // the source buffer its string_views point into - must outlive both this
    // Checker and any SymbolTable check() returns.
    explicit Checker(const ast::Program& program);

    // Runs all four passes and returns the symbol table, or nullopt if any
    // diagnostic reached Severity::Error.
    //
    // The same contract as tokenize() and parse_program(): a phase returns its
    // product or nothing, and the caller tests the optional rather than
    // inspecting diagnostics to decide whether to continue. Diagnostics are
    // still worth printing when this succeeds, because a warning-only run
    // returns a table.
    //
    // The returned table is a VIEW over `program`; see symbol_table.hpp.
    [[nodiscard]] std::optional<SymbolTable> check();

    // Everything the four passes reported, including on success. The driver
    // prints this unconditionally and then branches on check()'s optional -
    // two separate questions, deliberately answered by two separate members.
    [[nodiscard]] const std::vector<Diagnostic>& get_diagnostics() const;

  private:

    // Pass 1. Visits every declaration, inserts its name into the matching
    // table, and reports a redeclaration where one comes back. Looks at names
    // ONLY - a morphism's dom, cod and body are untouched here, because the
    // objects they name may not be declared until later in the file.
    void collect_declarations();

    // Pass 2. Visits every declaration and checks that every name it USES is
    // declared: a morphism's dom and cod, and every name in its body. Object
    // declarations have nothing to resolve. Each lookup reports independently,
    // so `morphism f : A \to B;` with neither object declared is two
    // diagnostics (ast.hpp requires A and B to be underlined separately).
    void resolve_declarations();

    // Pass 2's recursive half: resolves every name in one morphism body.
    //
    // VERIFIES AND DISCARDS. The resolved declarations are not recorded
    // anywhere, so pass 4 looks the same names up again. That is free at this
    // scale and it keeps the AST immutable - the tree stays a record of what
    // the user wrote rather than accumulating each pass's conclusions.
    void resolve_expression(const ast::MorphExpr& expr);

    // Pass 3. Rejects a definition that depends on itself, directly or through
    // any chain of other morphisms.
    //
    // A DIFFERENT KIND OF WALK from the two above. Passes 1 and 2 traverse the
    // tree; this traverses a GRAPH whose nodes are morphism declarations and
    // whose edges are "mentions in its body", following those edges through
    // the symbol table. One MorphExpr can never contain a cycle - it is a
    // finite tree the parser built - so nothing in pass 2 could have caught
    // this.
    //
    // Why it is an error at all: without recursion, a definition that depends
    // on itself has no normal form, so rejecting cycles is what makes every
    // layer-0 program terminate. If recursion is ever admitted, this pass
    // stops being a rejection and becomes the thing that identifies recursive
    // definitions.
    void check_acyclic();

    // Pass 4. §5's typing rules: every composite's ends must meet, and every
    // body must have the signature its declaration claims.
    //
    // CHECKS RATHER THAN INFERS, which is 0003's doing. Signatures are
    // mandatory, so every declared morphism has a type before any body is
    // read: the left-hand side of the comparison is always in hand, and a body
    // is measured against a claim the program already made rather than used to
    // discover one.
    //
    // That is also why this pass needs none of pass 3's machinery. A
    // reference's type is its referent's DECLARED signature, so nothing here
    // recurses into another declaration - no graph, no colour map, no
    // termination argument to make. It is safe to run after pass 3 even on the
    // cyclic program pass 3 has just rejected.
    //
    // One composite form, one failure: `\circ` is the only expression that can
    // be rejected here, because signature lookup and `\id_A` both read their
    // answer off something pass 2 already proved to exist. A later layer's
    // notation will add rules; at layer 0 the entire typing discipline is the
    // domain condition of composition.
    //
    // VERIFIES AND DISCARDS, like resolve_expression. No derived signature is
    // recorded anywhere, so §7's IR builder will derive them all again. When
    // that becomes worth avoiding - annotate the AST in place, or keep a side
    // table keyed by node - TypeWalk::type_of is the single place to hook it,
    // and Signature moves out of check.cpp into sema/signature.hpp.
    void check_types();

    // The only two writers of `diagnostics`. They exist so that the Diagnostic
    // aggregate is constructed in exactly one place per severity, rather than
    // in each of the ten or so branches that report something.
    //
    // A Note is never standalone: it must be pushed IMMEDIATELY after the
    // error it belongs to, because that adjacency is the only thing that
    // associates them. The only test that can catch a violation is a golden
    // file containing both lines, which is what makes the redeclaration and
    // cycle cases load-bearing in tests/sema.
    void error(SourceLocation loc, std::string message);
    void note(SourceLocation loc, std::string message);

  };

}
