// ===========================================================================
//  Round-tripping every token kind through its spelling and back
// ===========================================================================
//  token.hpp records that spellings are written down TWICE on purpose: the
//  switch behind token_kind_spelling maps kind -> spelling for diagnostics,
//  and keyword_or_identifier / command / punctuation map spelling -> kind for
//  lexing. Nothing makes the two directions agree. -Wswitch cannot help -
//  it catches a missing case, never a wrong string - so renaming a primitive
//  and editing only one side produces a compiler that rejects the spelling its
//  own error messages demand. That header names this test as the cheap way out
//  and prefers it to restructuring, and this is it.
//
//  THE PROPERTY: for every kind with a source spelling, stripping the quotes
//  from token_kind_spelling and feeding the result back through the reverse
//  lookup returns that same kind. Divergence in either direction fails here.
//
//  TWO THINGS IT ALSO PINS DOWN, because they are free once the loop exists:
//
//    - THE QUOTING. token.hpp calls the quotes "the one real decision here",
//      and the test asserts the iff: a kind has a quoted spelling exactly when
//      it has a spelling to quote. Identifier stands for infinitely many
//      strings and Eof for none, so those two read as prose and must not be
//      quoted - `expected 'an identifier'` is the bug being prevented.
//
//    - INJECTIVITY. Two kinds sharing a spelling cannot both round-trip, since
//      the reverse lookup has one answer, so the loop rejects that too without
//      a second pass.
//
//  WHY THIS IS NOT A GOLDEN CASE. Every other test in the project runs the
//  driver over a .gry file and compares output. This property has no source
//  text behind it: it is a claim about two tables, and the lookups are pure
//  functions over strings with no Lexer and no SourceLocation involved - which
//  is exactly the testability token.hpp claims for them. A golden would have
//  to print the tables and let a human notice the diff; this fails by name.
//
//  Silent on success, one line per diverging kind on stderr, exit 1 if any.
//  That is what lets the Makefile count it alongside the golden cases.
// ===========================================================================

#include "lexer/token.hpp"

#include <cstdint>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>

namespace {

  using rorke::lex::TokenKind;

  int failures = 0;

  void fail(TokenKind kind, std::string_view spelling, std::string_view what) {
    std::cerr << "token_roundtrip: " << rorke::lex::token_kind_name(kind)
              << " (" << spelling << "): " << what << '\n';
    ++failures;
  }

  // Which reverse lookup to ask is decided from the SPELLING, not from a
  // fourth table that could drift along with the other two: a backslash means
  // a control word, a lone character means punctuation, anything else is a
  // word. That is the lexer's own three-way partition, so a spelling that
  // changes category - a primitive losing its backslash, say - fails here
  // rather than being quietly looked up in the wrong table.
  std::optional<TokenKind> reverse(std::string_view spelling) {
    if (spelling.starts_with('\\')) {
      return rorke::lex::command(spelling);
    }
    if (spelling.size() == 1) {
      return rorke::lex::punctuation(spelling[0]);
    }
    return rorke::lex::keyword_or_identifier(spelling);
  }

}

int main() {

  // TokenKind has no Count enumerator on purpose: adding one would oblige
  // every exhaustive switch in token.cpp to handle a value that is not a
  // token. So the bound is Eof, which token.hpp fixes as the last enumerator.
  // A kind added AFTER Eof would be skipped here in silence; added anywhere
  // before it, as the enum's grouping intends, it is covered with no edit to
  // this file.
  const auto last = static_cast<std::uint32_t>(TokenKind::Eof);

  for (std::uint32_t i = 0; i <= last; ++i) {

    const auto kind = static_cast<TokenKind>(i);
    const std::string_view spelling = rorke::lex::token_kind_spelling(kind);

    const bool has_spelling =
        kind != TokenKind::Identifier && kind != TokenKind::Eof;

    const bool quoted = spelling.size() >= 2 &&
                        spelling.front() == '\'' && spelling.back() == '\'';

    if (!has_spelling) {
      if (quoted) {
        fail(kind, spelling,
             "quoted, but this kind stands for no one spelling");
      }
      continue;
    }

    if (!quoted) {
      fail(kind, spelling, "not quoted, but this kind has a source spelling");
      continue;
    }

    const std::string_view text = spelling.substr(1, spelling.size() - 2);
    const std::optional<TokenKind> back = reverse(text);

    if (!back) {
      fail(kind, spelling, "no reverse lookup accepts its own spelling");
    } else if (*back != kind) {
      std::string what = "its spelling looks up as ";
      what += rorke::lex::token_kind_name(*back);
      fail(kind, spelling, what);
    }
  }

  if (failures != 0) {
    std::cerr << "token_roundtrip: " << failures
              << " kind(s) diverged between spelling and lookup\n";
    return 1;
  }

  return 0;
}
