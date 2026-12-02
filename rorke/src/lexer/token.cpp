#include "lexer/token.hpp"

#include <optional>
#include <cassert>

namespace rorke::lex {

// Kind -> its own NAME, for token dumps and diagnostics: Semicolon maps to
// "Semicolon", not to ";". Every case returns the enumerator's spelling
// verbatim, with no abbreviations - the one-to-one correspondence is what makes
// a token dump readable against the enum.
//
// No default case, so adding an enumerator makes -Wswitch point here.
std::string_view token_kind_name(TokenKind tok) {

  switch(tok) {

    case TokenKind::Object:
      return "Object";

    case TokenKind::Morphism:
      return "Morphism";

    case TokenKind::Circ:
      return "Circ";

    case TokenKind::To:
      return "To";

    case TokenKind::Identity:
      return "Identity";

    case TokenKind::Semicolon:
      return "Semicolon";

    case TokenKind::Colon:
      return "Colon";

    case TokenKind::Equals:
      return "Equals";

    case TokenKind::Underscore:
      return "Underscore";

    case TokenKind::LBrace:
      return "LBrace";

    case TokenKind::RBrace:
      return "RBrace";

    case TokenKind::Identifier:
      return "Identifier";

    case TokenKind::Eof:
      return "Eof";

  }

  // Only reachable if a value outside the enumeration was cast into a
  // TokenKind. The assert aborts in debug; the return keeps the release build
  // well-defined, since falling off the end of a non-void function is UB.
  assert(false && "unhandled TokenKind");
  return "<invalid>";

}

std::string_view token_kind_spelling(TokenKind tok) {

  switch(tok) {

    case TokenKind::Object:
      return "'object'";

    case TokenKind::Morphism:
      return "'morphism'";

    case TokenKind::Circ:
      return R"('\circ')";

    case TokenKind::To:
      return R"('\to')";

    case TokenKind::Identity:
      return  R"('\id')";

    case TokenKind::Semicolon:
      return "';'";

    case TokenKind::Colon:
      return "':'";

    case TokenKind::Equals:
      return "'='";

    case TokenKind::Underscore:
      return "'_'";

    case TokenKind::LBrace:
      return "'{'";

    case TokenKind::RBrace:
      return "'}'";

    case TokenKind::Identifier:
      return "an identifier";

    case TokenKind::Eof:
      return "end of input";

  }

  // Only reachable if a value outside the enumeration was cast into a
  // TokenKind. The assert aborts in debug; the return keeps the release build
  // well-defined, since falling off the end of a non-void function is UB.
  assert(false && "unhandled TokenKind");
  return "<invalid>";

}
// Total: a run of letters always has an answer, since "not a keyword" is
// Identifier. Two comparisons is the right implementation at two keywords - a
// table or perfect hash earns its place at fifty, not here - but the shape is
// such that layer 4's `functor` is one more line.
//
// std::string_view::operator== compares length first, then bytes. That length
// check is why `objectify` does not match `object`, and it is why strcmp would
// be wrong here rather than merely slower: a lexeme is a view into the middle
// of the source buffer with no NUL after it, so strcmp would read on into the
// rest of the file looking for a terminator that may not exist at all.
TokenKind keyword_or_identifier(std::string_view lexeme) {

  if (lexeme == "object") return TokenKind::Object;

  if (lexeme == "morphism") return TokenKind::Morphism;

  return TokenKind::Identifier;
}

// Partial: an unrecognised control word is a hard lexical error, so there is no
// fallback kind to return and the result must be an optional. That asymmetry
// against keyword_or_identifier above IS the sigil property - the backslash
// partitions the vocabulary into language and user, so a plaintext name can
// never collide with a primitive and a mistyped primitive can never be silently
// reinterpreted as a name.
//
// The lexeme passed in includes the leading backslash, so the keys do too.
std::optional<TokenKind> command(std::string_view lexeme) {

  if (lexeme == R"(\circ)") return TokenKind::Circ;

  if (lexeme == R"(\id)") return TokenKind::Identity;

  if (lexeme == R"(\to)") return TokenKind::To;

  return std::nullopt;

}

// Partial, for the same reason: an unexpected character has no kind.
std::optional<TokenKind> punctuation(char c) {

  if (c == ':') return TokenKind::Colon;

  if (c == '=') return TokenKind::Equals;

  if (c == ';') return TokenKind::Semicolon;

  if (c == '_') return TokenKind::Underscore;

  if (c == '{') return TokenKind::LBrace;

  if (c == '}') return TokenKind::RBrace;

  return std::nullopt;

}

}
