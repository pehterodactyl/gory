#pragma once

#include "lexer/token.hpp"

#include "support/diagnostic.hpp"
#include "support/source_location.hpp"

#include "ast/ast.hpp"

#include <vector>
#include <cstddef>
#include <optional>
#include <string_view>
#include <string>

// ===========================================================================
//  The parser - tokens in, a tree out
// ===========================================================================
//  The second half of the front end, and the mirror of lexer.hpp: below that
//  header everything is characters, above this one everything is structure.
//  The parser never sees a character and never learns the filename, so every
//  parser test is a token vector built in a test file with no filesystem and
//  no Lexer involved.
//
//  WHAT IT DOES NOT DO. No name is resolved, no type is computed, nothing is
//  looked up in a table. `object A; object A;` parses; so does a body naming a
//  morphism that does not exist. The parser answers only "what structure do
//  these kinds form?", and every question about meaning belongs to the checker.
//  decisions/0006 pushes one more question across that line than is usual:
//  declaration order carries no meaning, so the parser cannot even reject a use
//  above its declaration.
//
//  PRECONDITION on the token vector, unchecked: it ends with an Eof token.
//  tokenize() always appends one, so this holds for anything the lexer
//  produced, and it is what makes peek() total - there is always a token, so no
//  lookahead needs a bounds test. A hand-assembled vector without one is
//  undefined behaviour on the first peek(), which is worth an assert in the
//  constructor if parser tests ever build vectors by hand.
//
//  LIFETIME OBLIGATION, stronger than the lexer's. Token::text views the
//  caller's source buffer, and every string_view in the tree this returns is
//  copied from a token - so the buffer must outlive not just the Parser but the
//  Program it hands back, and any diagnostic rendered from it. The Parser owns
//  its tokens and still owns nothing the tree points at.
//
//  SINGLE USE: parse_program() consumes the token vector as it walks and moves
//  the tree out. One Parser per source file, the same contract Lexer carries.
//
//  ERROR POLICY - decisions/0007. A malformed declaration is reported, skipped
//  past the next `;`, and parsing continues, so one run reports as many errors
//  as the file has declarations. Three rules follow and every function below
//  obeys them:
//
//    - nullopt means REPORTED, NOTHING TO BUILD. It never means abort. This is
//      the same contract the lexer's scanners carry, one phase down.
//    - the abort decision is made ONCE, at the end of parse_program(), by the
//      severity test tokenize() already uses. No half-built tree escapes.
//    - only ONE function repositions the cursor on failure, and it is not any
//      of the parse functions. See skip_to_next_declaration().
// ===========================================================================

namespace rorke::parse {

  class Parser {
    // Owned, by value. The lexer is finished with them by the time a Parser
    // exists, so there is no second owner to share with and nothing to gain
    // from a view.
    //
    // NEVER MODIFIED after construction. Nothing here pushes, erases or
    // reorders, and that is load-bearing rather than incidental: it is what
    // makes the reference peek() returns safe to hold across an advance(),
    // since no reallocation can occur to invalidate it.
    std::vector<lex::Token> tokens;
    
    // Accumulated, never consulted for control flow until the end. Severity is
    // what decides failure, so nothing here is a flag - see the note on error().
    std::vector<Diagnostic> diagnostics;

    // THE CURSOR, AND THE WHOLE OF IT. Lexer needs three of these - line,
    // column and offset - because it BUILDS locations out of character
    // positions and they cannot be recovered from one another cheaply. The
    // parser builds none: every token already carries its span, so a
    // diagnostic's location is read out of a token rather than computed, and
    // nothing here needs to know what a line is.
    //
    // An index rather than an iterator or a pointer, so that it survives the
    // vector being moved into the member above, and so that bounds are a
    // question about a number rather than a comparison against end().
    std::size_t index = 0; 
 
  public:
      // The entry point, and the only parse function the driver can reach.
      //
      // Four jobs, which is one more than it looks: it loops over
      // declarations, dispatches on the leading keyword, drives recovery when a
      // declaration fails, and applies the severity gate at the end. tokenize()
      // sets that precedent - a phase's public function both walks and decides
      // whether the walk succeeded.
      //
      // Returns nullopt if any Error-severity diagnostic was recorded, so a
      // caller that gets a Program knows every declaration in it parsed. The
      // diagnostics are still there to print either way.
      std::optional<ast::Program> parse_program();

      // const, so a driver holding a `const Parser&` after parsing can still
      // read the diagnostics. By reference so nothing is copied, and const so
      // the caller cannot append to them. Identical in shape to the lexer's,
      // deliberately: one accessor convention per phase boundary.
      const std::vector<Diagnostic>& get_diagnostics() const;

      // explicit, so that a function taking a Parser cannot silently accept a
      // bare token vector.
      //
      // By value and moved in. tokenize() hands its vector over by value
      // already, so `Parser p(std::move(*tokens));` copies nothing.
      explicit Parser(std::vector<lex::Token> tokens);

  private:

      // --- The floor: nothing below these ---------------------------------
      //
      // Four layers, each one thicker than the last, so that "did the cursor
      // move?" has exactly one answer per layer:
      //
      //   peek / advance    the primitives
      //   check             kind test, consumes nothing
      //   match             check + advance, reports nothing
      //   expect            match + report on failure

      // The current token, without consuming it.
      //
      // TOTAL - there is always a token to return, because of the trailing Eof
      // the precondition above guarantees. Lexer::peek() has to invent a '\0'
      // at end of input; this one never has a missing case, which is why no
      // parse function begins by asking whether a token is there.
      //
      // Returns a const reference: no copy, and a caller cannot edit the token
      // stream through it. Safe to hold across an advance() for the reason
      // given on `tokens` - the vector is never modified, so the reference
      // cannot be invalidated.
      const lex::Token& peek() const;

      // Whether the cursor is on Eof.
      //
      // Expressed as the token's KIND, not as `index == tokens.size()`. The two
      // coincide only while advance() refuses to step past Eof, and saying it
      // this way makes the property hold by construction rather than by two
      // functions agreeing.
      bool at_end() const;

      // Consume one token.
      //
      // The only function that moves the cursor forward one step, and the place
      // peek()'s totality is enforced: it must NOT advance past Eof. If it can,
      // peek() reads off the end of the vector and every guarantee above is
      // void.
      void advance();

      // Whether the current token is of that kind. Consumes nothing.
      //
      // ONE CALLER, and it is match() directly above - no parse function asks
      // this question itself. That is the layering working rather than an
      // accident: parse_program's dispatch reads better as a switch on
      // peek().kind, and every other site that tests a kind also wants to
      // consume it, which is match or expect by definition. The helper earns
      // its place as the predicate those two share, not as a tool for the
      // productions, and it is the reason match() has no `peek().kind ==` in
      // it to go stale against this one.
      bool check(lex::TokenKind kind) const;

      // Consume the current token if it is of that kind, and hand it back.
      // nullopt means it was not - which is NOT an error: this is the helper
      // for OPTIONAL syntax, and it reports nothing.
      //
      // Returns the token rather than a bool because one of its two call sites
      // needs it. The composition loop must capture the `\circ` it consumed,
      // since 0004 obliges Compose to store that operator's own span and it
      // exists nowhere else. The optional still reads as a condition, so
      // `if (match(Equals))` works for the sites that ignore the token.
      std::optional<lex::Token> match(lex::TokenKind kind);

      // Consume the current token if it is of that kind, otherwise report.
      // nullopt means reported - the caller returns nullopt in turn and does
      // nothing else. This is the helper for REQUIRED syntax.
      //
      // Returns the token for a reason worth stating: the alternative, a bool,
      // would force the caller to peek() and stash the token BEFORE calling,
      // because afterwards the cursor has moved. That splits a capture into two
      // statements with an order that can be got wrong, and ObjectDecl needs
      // both the identifier's text and its loc.
      //
      // message is a string_view, NOT a sink std::string like error()'s below.
      // The asymmetry is deliberate: error() always consumes its message, so
      // moving one in is free, while expect() usually SUCCEEDS and would
      // otherwise build a std::string on the common path only to discard it.
      std::optional<lex::Token> expect(lex::TokenKind kind, std::string_view message);

      // Append a diagnostic. Does NOT stop anything - the same contract as
      // Lexer::error, and the reason neither phase carries a had_error flag:
      // severity decides failure, once, at the end.
      //
      // Takes a SourceLocation rather than an index, so that the CALL SITE
      // chooses the span. The right span is usually peek().loc, but not always
      // - a function reporting about a token it has already consumed needs the
      // one it remembered, and a helper that guessed from the cursor would be
      // silently wrong exactly there.
      //
      // message by value: a sink parameter, as in the lexer. A caller passing a
      // temporary has it moved in for free and the body moves it into the
      // vector, so there is one allocation total.
      void error(SourceLocation loc, std::string message);

      // Recovery, and the ONLY function that repositions the cursor on failure.
      //
      // Postcondition: the cursor is just PAST the next `;`, or on Eof if there
      // is none. Both outcomes are success, which is why this returns void -
      // the caller has no different action to take, and parse_program's own
      // at_end() check handles the second case.
      //
      // MUST CONSUME AT LEAST ONE TOKEN unless already at Eof. If it can return
      // without moving, and the dispatch that triggered it also built nothing
      // and consumed nothing, parse_program spins forever on the same token.
      // The concrete case is a stray `;` at top level, so a cursor already on a
      // semicolon consumes it rather than stopping at it.
      //
      // Why this lives here and not inside the declaration parsers: 0007. The
      // loop is the only place that knows a declaration boundary is a safe
      // restart point, and a sub-parser that resynchronised on `;` would eat
      // the terminator its caller is about to require - inventing a second
      // diagnostic for one mistake.
      void skip_to_next_declaration();

      // --- One function per production -------------------------------------
      //
      // Shared contract, from 0007: each returns nullopt having already
      // reported, and NONE of them moves the cursor to recover. A failure
      // leaves the cursor wherever the mistake was found and hands the problem
      // to parse_program.
      //
      // `name` has no function here, and that is 0005 and grammar.md agreeing:
      // it expands to a single identifier token, so there is nothing to parse
      // that expect(Identifier, ...) does not already do.

      // `object A ;`
      std::optional<ast::ObjectDecl> parse_object_declaration();

      // `morphism f : A \to B [ = expr ] ;`
      //
      // The only production with an optional element, so the only one whose
      // body is a match() rather than an expect().
      std::optional<ast::MorphismDecl> parse_morphism_declaration();

      // `atomic morphism, { "\circ", atomic morphism }`
      //
      // ITERATIVE, and that is not a style preference. 0002 requires left
      // nesting, so this parses one atom into a local and folds what it has so
      // far into the lhs of each new Compose. Recursing with the left operand
      // as a parameter - the natural shape if you write the production
      // right-recursively - would quietly produce `f \circ (g \circ h)` and
      // violate 0002 with no test necessarily catching it.
      std::optional<ast::MorphExpr> parse_morphism_expression();

      // `name | "\id" "_" "{" name "}"`
      //
      // Returns a MorphExpr, not the narrower variant of the two atom types it
      // can actually produce, so that the caller above can treat an atom and a
      // composite uniformly without re-wrapping at every use.
      std::optional<ast::MorphExpr> parse_atomic_morphism();

  };

}
