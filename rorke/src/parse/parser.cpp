#include "parse/parser.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <cassert>

namespace rorke::parse {

  namespace {

    // A name used where a declared object is expected, built from the token an
    // expect(Identifier, ...) returned. File-local and not a member: it touches
    // no parser state, so it has no business in the class's interface, and it is
    // not a parse function either - it consumes nothing and moves no cursor.
    ast::ObjectRef object_ref(const lex::Token& tok) {
      return ast::ObjectRef{tok.text, tok.loc};
    }

  }

  // `object A ;`
  //
  // Entered with the cursor ON the keyword, which the dispatch in
  // parse_program has already confirmed - hence a bare advance() rather than an
  // expect that could never fail. The ObjectDecl takes the IDENTIFIER's span,
  // not the keyword's, per 0005.
  std::optional<ast::ObjectDecl> Parser::parse_object_declaration() {

    using enum lex::TokenKind;
    advance();

    std::optional<lex::Token> name = expect(Identifier, "expected an object name");
    if (!name) {return std::nullopt;}

    std::optional<lex::Token> semi = expect(Semicolon, "expected a semicolon");
    if (!semi) {return std::nullopt;}

    return ast::ObjectDecl{name->text, name->loc};

  }

  // `morphism f : A \to B [ = expr ] ;`
  //
  // The same skeleton as above with six terminals instead of two, and one
  // match() among the expects: the body is OPTIONAL, and its absence is a
  // generator rather than an error (0003).
  //
  // Each failure returns immediately. Falling through to the next expect would
  // report a second problem about a declaration already known to be misread.
  std::optional<ast::MorphismDecl> Parser::parse_morphism_declaration() {

    using enum lex::TokenKind;
    advance();

    std::optional<lex::Token> mism_name = expect(Identifier, "expected a morphism name");
    if (!mism_name) {return std::nullopt;}

    std::optional<lex::Token> col = expect(Colon, "expected a colon");
    if (!col) {return std::nullopt;}

    std::optional<lex::Token> dom_tok = expect(Identifier, "expected an object name");
    if (!dom_tok) {return std::nullopt;}

    std::optional<lex::Token> to = expect(To, R"(expected '\to')");
    if (!to) {return std::nullopt;}

    std::optional<lex::Token> cod_tok = expect(Identifier, "expected an object name");
    if (!cod_tok) {return std::nullopt;}

    // nullopt here MEANS something: no body, so a generator. That is why a
    // failed body parse below must return rather than leave this empty - the
    // two states are indistinguishable once stored.
    std::optional<ast::MorphExpr> body = std::nullopt;
    if (match(Equals)) {
      body = parse_morphism_expression();
      if (!body) {return std::nullopt;}
    }

    std::optional<lex::Token> semi = expect(Semicolon, "expected a semicolon");
    if (!semi) {return std::nullopt;}

    // dom before cod - source order, and both the same type, so a transposition
    // here would compile and silently reverse every signature.
    return ast::MorphismDecl{mism_name->text, mism_name->loc,
                             object_ref(*dom_tok), object_ref(*cod_tok),
                             std::move(body)};
  }

  // `atomic morphism, { "\circ", atomic morphism }`
  //
  // Iterative, and that is 0002: each turn folds everything parsed so far into
  // the lhs of a new Compose, giving `(f \circ g) \circ h`. Recursing instead
  // would nest the other way.
  //
  // Contains no expect() and no error() - every failure here is propagated from
  // the atom parser, which has already reported. On the way out the abandoned
  // accumulator frees its whole subtree, so a failed parse leaks nothing.
  std::optional<ast::MorphExpr> Parser::parse_morphism_expression() {

    using enum lex::TokenKind;

    std::optional<ast::MorphExpr> first = parse_atomic_morphism();
    if (!first) {return std::nullopt;}
    ast::MorphExpr acc = std::move(*first);

    // The token is captured, not just tested: Compose::loc is this operator's
    // own span and it exists nowhere else in the tree.
    while (std::optional<lex::Token> circ = match(Circ)) {

      std::optional<ast::MorphExpr> next = parse_atomic_morphism();
      if (!next) {return std::nullopt;}

      acc = ast::MorphExpr{ast::Compose{
        std::make_unique<ast::MorphExpr>(std::move(acc)),
        std::make_unique<ast::MorphExpr>(std::move(*next)),
        circ->loc}};
    }

    return acc;
  }

  // `name | "\id" "_" "{" name "}"`
  //
  // The only parse function that is not entered by a dispatch, so it IS the
  // dispatch: an unexpected token here is its own to report, and it must not
  // advance past one it cannot use.
  std::optional<ast::MorphExpr> Parser::parse_atomic_morphism() {

    using enum lex::TokenKind;

    // match, not peek: the Identifier branch needs the token anyway, and match
    // both tests and consumes.
    if (std::optional<lex::Token> name = match(Identifier)) {
      return ast::MorphExpr{ast::MorphRef{name->text, name->loc}};
    }

    if (match(Identity)) {

      std::optional<lex::Token> under = expect(Underscore, "expected an underscore");
      if (!under) {return std::nullopt;}

      std::optional<lex::Token> open = expect(LBrace, "expected a left brace");
      if (!open) {return std::nullopt;}

      std::optional<lex::Token> name = expect(Identifier, "expected an object name");
      if (!name) {return std::nullopt;}

      std::optional<lex::Token> close = expect(RBrace, "expected a right brace");
      if (!close) {return std::nullopt;}

      return ast::MorphExpr{ast::IdMorph{object_ref(*name)}};
    }

    // No single kind to name as expected - two different tokens can legally
    // start an atom - so this is the one error() call in the expression half.
    // peek() for the span and the spelling; the offending token is NOT consumed.
    error(peek().loc, R"(expected a morphism name or '\id', found )" +
                      std::string(lex::token_kind_spelling(peek().kind)));
    return std::nullopt;

  }

  // The precondition peek()'s totality rests on: a trailing Eof, which
  // tokenize() always appends. Asserted on the MEMBER, not the parameter - the
  // mem-initializer above has already moved out of tokens_vect, so reading it
  // here would test an empty vector and call back() on it.
  Parser::Parser(std::vector<lex::Token> tokens_vect) : tokens(std::move(tokens_vect)) {
    assert(!tokens.empty() && tokens.back().kind == lex::TokenKind::Eof);
  }

  // `{ object declaration | morphism declaration }, ? end of input ?`
  //
  // Four jobs, which is one more than it looks: loop, dispatch, recovery, and
  // the severity gate. tokenize() sets that precedent - a phase's public
  // function both walks and decides whether the walk succeeded.
  std::optional<ast::Program> Parser::parse_program() {
    ast::Program program;
    using enum lex::TokenKind;

    while (!at_end()) {

      // Declared INSIDE the loop, deliberately. std::move leaves an optional
      // engaged, so one hoisted above the loop would still report has_value()
      // after being moved from - and the next iteration that parsed nothing
      // would push a moved-from Decl. Fresh scope makes that unwritable.
      std::optional<ast::Decl> decl;

      // A default case, which breaks this project's usual no-default rule for
      // switches over a TokenKind. Here exactly two kinds are legal and every
      // other one is a user error, so the default IS the error path - adding a
      // token to the language should not make this function stop compiling.
      switch(peek().kind) {
        case Object:
          if (auto d = parse_object_declaration()) {
            decl = std::move(*d);
          }
          break;
        case Morphism:
          if (auto d = parse_morphism_declaration()) {
            decl = std::move(*d);
          }
          break;
        default:
          error(peek().loc, R"(expected either a morphism declaration or object declaration, found )"
             + std::string(lex::token_kind_spelling(peek().kind)));
          break; 
      }

      // One recovery site for all THREE failure routes - a failed object
      // declaration, a failed morphism declaration, and an unrecognised leading
      // token - because each leaves decl empty. That is why the default branch
      // above reports and does nothing else, and it is 0007's rule that only
      // this function repositions the cursor.
      if (decl) {program.decls.push_back(std::move(*decl));}
      else {skip_to_next_declaration();}
    }

    // Severity, not emptiness: a Warning-only run describes a legal program and
    // must still compile. Textually the same gate as tokenize()'s, so the two
    // phases read as one convention rather than two implementations.
    const bool has_err = std::any_of(diagnostics.begin(), diagnostics.end(), 
          [](const Diagnostic &d) {return d.severity == Severity::Error; });

    if (has_err) return std::nullopt;

    return program;
  }

  const lex::Token& Parser::peek() const {
    return tokens[index];
  }

  bool Parser::at_end() const {
    return peek().kind == lex::TokenKind::Eof;
  }

  // The guard is the point: stopping at Eof is what keeps peek() total.
  void Parser::advance() {
    if (!at_end()) {
      index++;
    }
  }

  bool Parser::check(lex::TokenKind kind) const {
    return peek().kind == kind;
  }

  std::optional<lex::Token> Parser::match(lex::TokenKind kind) {
    if (check(kind)) {
      lex::Token tok = peek();
      advance();
      return tok;
    }
    return std::nullopt;

  }

  // The message must read as a fragment that ", found ..." completes, so
  // "expected a semicolon" works and "semicolon missing" does not. Nothing in
  // the parameter's type says so.
  std::optional<lex::Token> Parser::expect(lex::TokenKind kind, std::string_view message) {
    std::optional<lex::Token> tok = match(kind);

    if (!tok) {
      error(peek().loc, std::string(message) + ", found "
                  + std::string(lex::token_kind_spelling(peek().kind))); 
      return std::nullopt;
    }

    return tok;

  }

  void Parser::error(SourceLocation loc, std::string message) {
    diagnostics.push_back(Diagnostic{
      .severity = Severity::Error,
      .loc = loc,
      .message = std::move(message),
    });
  }

  void Parser::skip_to_next_declaration() {
    using enum lex::TokenKind;    

    while (!at_end()) {
      if (match(Semicolon)) {
        break;
      }
      advance();
    }
  }

  const std::vector<Diagnostic>& Parser::get_diagnostics() const {
    return diagnostics;
  }

}
