#include "lexer/lexer.hpp"

#include <algorithm>
#include <cassert>
#include <string>

namespace rorke::lex {

// ===========================================================================
//  Character classification
// ===========================================================================
//  Hand-written range tests rather than <cctype>, for two reasons.
//
//  std::isalpha is LOCALE-DEPENDENT: under a different locale it can classify
//  additional bytes as letters, so which identifiers the language accepts would
//  depend on the environment the compiler runs in. For a language whose spec
//  says "ASCII letters", a range test makes the spec and the code the same
//  statement.
//
//  And <cctype> takes an int that must be representable as unsigned char. Plain
//  char is signed on x86, so a pasted em-dash or smart quote reaches these as a
//  NEGATIVE value, which is undefined behaviour there and merely false here.
//
//  In an anonymous namespace: file-local linkage, so they do not leak into
//  rorke::lex and the compiler may inline them freely.
// ===========================================================================
namespace {

  // TWO ranges, not one. ASCII puts A-Z at 65-90 and a-z at 97-122 with six
  // characters wedged between: [ \ ] ^ _ and backtick. A single
  // c >= 'A' && c <= 'z' would classify BACKSLASH and UNDERSCORE as letters -
  // both terminals in this grammar - and the command dispatch would never fire
  // because '\' would be munched into an identifier.
  constexpr bool is_letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  }

  // One range, and this is the only contiguity the C++ standard actually
  // guarantees - '0' through '9' are required to be consecutive, letters are
  // not (EBCDIC has gaps inside a-z).
  constexpr bool is_number(char c) {
    return (c >= '0' && c <= '9');
  }

  // '\r' is here because of the CRLF decision in advance(): only '\n'
  // increments the line, so a carriage return has to be skippable as ordinary
  // whitespace. Without it, a file edited on Windows reaches the dispatch
  // holding a '\r' and dies with "unexpected character" on line 1.
  constexpr bool is_whitespace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
  }

}

// ===========================================================================
//  Construction
// ===========================================================================

// Binds the lexer to a buffer and puts both cursors at the start of it.
//
// Note that "the start" is not the same number for both: index is 0 because it
// is an offset into a buffer, while line and column are 1 because source
// positions are 1-based. This constructor is the single place in the program
// where that discrepancy is established, and every line number the compiler
// ever reports traces back to it.
//
// Initialised in the member initializer list rather than assigned in the body,
// and in declaration order (-Wreorder enforces the order). tokens and
// diagnostics are absent on purpose: a std::vector default-constructs itself
// empty whether mentioned or not, whereas the three scalars left out would be
// indeterminate.
Lexer::Lexer(std::string_view source)
  : line_num(1), col_num(1), index(0), text(source) {
}

// ===========================================================================
//  The driver
// ===========================================================================

// Runs the scanner to exhaustion and produces the whole token stream, or
// nullopt if any error was recorded.
//
// One token per iteration of the outer loop. The inner loops live inside
// whichever scanner gets chosen.
std::optional<std::vector<Token>> Lexer::tokenize() {

  while (!at_end()) {

    skip_trivia();

    // NOT redundant with the loop condition. A file ending in whitespace or a
    // comment reaches end-of-input DURING the skip, and without this test the
    // dispatch would run on a token that is not there.
    if (at_end()) break;

    std::optional<Token> tok = next_token();

    // nullopt means the scanner already reported and already consumed. Nothing
    // to push, and nothing to decide here - see the end of this function.
    if (tok) tokens.push_back(*tok);

  }

  // Eof unconditionally, so the stream is never empty and the parser's
  // lookahead is total. An empty source file - a legal program, the empty
  // signature - yields exactly this one token, at line 1 column 1 with length 0.
  tokens.push_back(make_token(TokenKind::Eof, index, line_num, col_num));

  // The whole-lex verdict, computed ONCE and here. Deriving it from the
  // diagnostics rather than from a had_error flag means there is one source of
  // truth and nothing to forget setting - and it gets warnings right for free,
  // where a bool named had_error is exactly the thing someone sets when
  // emitting a warning, making a legal program fail to compile.
  const bool has_err = std::any_of(
      diagnostics.begin(), diagnostics.end(),
      [](const Diagnostic& d) { return d.severity == Severity::Error; });

  if (has_err) return std::nullopt;

  // std::move, not a copy. tokens is a MEMBER, so copy elision does not apply
  // to it - a plain `return tokens;` would duplicate every token in the file
  // and then destroy the original. This is also what makes a Lexer single-use.
  return std::move(tokens);
}

// Scans exactly one token from the current position.
//
// Single-character dispatch: peek() once to decide WHICH form starts here, and
// the chosen scanner loops until that form ends. This is the lexical
// counterpart of the parser's one-token lookahead - it is what makes the lexer a
// flat branch instead of a search.
//
// Deliberately does NOT skip trivia. That stays in tokenize(), because the
// at_end() test after skipping is loop control; if the skip lived here, this
// function would sometimes return nothing for reasons that are not errors, and
// nullopt would mean two different things.
std::optional<Token> Lexer::next_token() {
  if (is_letter(peek()))   return scan_identifier();
  if (peek() == '\\')      return scan_command();
  return scan_punctuation();
}

// ===========================================================================
//  The scanners
// ===========================================================================

// A run of letters and digits: Object, Morphism, or Identifier.
//
// The only scanner that cannot fail. Keywords and identifiers share one scanner
// because the dispatch has nothing to branch on - both start with a letter and
// both munch letters - so the word is munched first and classified afterwards.
std::optional<Token> Lexer::scan_identifier() {

  // Captured BEFORE any advance(), or the span would start one character late -
  // and for a token right after a newline, a whole line late.
  const std::size_t start_index = index;
  const std::uint32_t start_line = line_num;
  const std::uint32_t start_col = col_num;

  // Maximal munch. Letters start an identifier, letters OR digits continue it,
  // which is why these are two different tests: it keeps `1A` from lexing as an
  // identifier while allowing `A1` as the ASCII transcription of A-sub-1.
  while (is_letter(peek()) || is_number(peek())) {
    advance();
  }

  const std::size_t length = index - start_index;
  const TokenKind kind = keyword_or_identifier(text.substr(start_index, length));

  return make_token(kind, start_index, start_line, start_col);
}

// A TeX control word: a backslash followed by a maximal run of letters.
//
// No digits, and that is forced by the notation rather than chosen - TeX
// commands never contain digits precisely so that \pi_1 parses as \pi then the
// subscript. A consequence worth knowing: \idA munches as ONE command named
// `idA`, not \id followed by A. Juxtaposition is unavailable at the lexical
// level, which is exactly why \id_{A} needs the underscore and braces.
std::optional<Token> Lexer::scan_command() {

  const std::size_t start_index = index;
  const std::uint32_t start_line = line_num;
  const std::uint32_t start_col = col_num;

  // The dispatch already established this is a backslash.
  advance();

  while (is_letter(peek())) {
    advance();
  }

  const std::size_t length = index - start_index;

  // A maximal run of letters may be EMPTY: a lone '\' at end of line, or '\{'.
  // Worth its own message rather than falling through to the table miss, which
  // would say "unknown command \" - true and useless. The span is already
  // correct with no special arithmetic, since exactly one character was
  // consumed.
  //
  // Note what is NOT done here: the offending next character is left unread. On
  // '\{' this reports the stray backslash and then '{' lexes normally as
  // LBrace - one diagnostic instead of two, and no legitimate token swallowed.
  if (length == 1) {
    error(span(start_index, start_line, start_col),
          R"(expected a command name after '\')");
    return std::nullopt;
  }

  const std::string_view lexeme = text.substr(start_index, length);
  const std::optional<TokenKind> kind = command(lexeme);

  if (!kind) {
    // std::string(lexeme) is required: a string_view does not concatenate onto
    // a string literal, and `"literal" + view` would not compile at all.
    error(span(start_index, start_line, start_col),
          "unknown command " + std::string(lexeme));
    return std::nullopt;
  }

  // *kind, not kind - make_token takes a TokenKind, and the optional has
  // already been checked, so the unchecked dereference is the right one.
  return make_token(*kind, start_index, start_line, start_col);
}

// One punctuation character, or the unexpected-character error.
//
// Owns both, because "this is not any punctuation I know" is this function's
// business rather than the driver's. Keeping the character list here means
// layer 1 - which adds \langle, \rangle, ',' and probably parentheses - edits
// this function and the table, never tokenize().
std::optional<Token> Lexer::scan_punctuation() {

  const std::size_t start_index = index;
  const std::uint32_t start_line = line_num;
  const std::uint32_t start_col = col_num;

  const char c = peek();

  // Consumed BEFORE the check, and unconditionally. This is the one error path
  // with a correctness obligation beyond reporting: the dispatch only peeked,
  // so if this returned without consuming, the outer loop would dispatch on the
  // same character forever. Compare scan_command(), where the backslash has
  // already guaranteed progress.
  advance();

  const std::optional<TokenKind> kind = punctuation(c);

  if (!kind) {
    error(span(start_index, start_line, start_col),
          std::string("unexpected character '") + c + "'");
    return std::nullopt;
  }

  return make_token(*kind, start_index, start_line, start_col);
}

// ===========================================================================
//  Trivia
// ===========================================================================

// Advances past everything the grammar does not care about, so that the cursor
// lands on the first character of a real token.
//
// Whitespace and comments INTERLEAVE - two comment lines separated by
// indentation - so this is one loop over both rather than two sequential
// one-shot skips, which would stop on the spaces before the second '#'.
//
// The whitespace case consumes a single character and lets the outer loop
// re-test; only the comment case needs an inner loop, because its exit
// condition differs from the outer one's.
void Lexer::skip_trivia() {
  while (true) {
    if (is_whitespace(peek())) {
      advance();
    }
    else if (peek() == '#') {
      // The at_end() test is NOT optional here, and the asymmetry with the
      // whitespace branch is instructive. A skip-WHILE loop is safe under the
      // sentinel, since '\0' is not whitespace. A skip-UNTIL loop is not, since
      // '\0' is not a newline either - so at end of input this condition would
      // stay true forever. The case that triggers it is mundane: a file whose
      // last line is a comment with no trailing newline.
      while (!at_end() && peek() != '\n') {
        advance();
      }
      // The '\n' itself is deliberately left unconsumed. It gets taken by the
      // whitespace branch on the next turn, so it passes through advance() as an
      // ordinary line break and the line counter is incremented in the one place
      // that counts lines.
    }
    else {
      // Reached at end of input too, without testing at_end(): peek() returns
      // '\0', which is neither whitespace nor '#'.
      break;
    }
  }
}

// ===========================================================================
//  The floor
// ===========================================================================

// True once the cursor has passed the last character.
//
// >= rather than ==, although == states the invariant exactly. The failure modes
// are asymmetric: if anything ever overshoots, == leaves this false FOREVER -
// peek() reads out of bounds and the loop never terminates, with the crash
// landing nowhere near the cause - while >= merely ends the scan.
bool Lexer::at_end() const {
  return index >= text.size();
}

// Consumes one character and keeps the line/column cursor correct.
//
// The only function that moves either cursor. Every source position in every
// diagnostic depends on it, which is why it has exactly one job and why the
// queries below are const - the compiler then enforces that peek() cannot move
// anything.
//
// CRLF: only '\n' increments the line. On a Windows file the '\r' falls into the
// else branch and bumps the column, which is harmless since nobody reads the
// column of a line terminator, and the '\n' immediately after does the real
// work. One line break counted, correct numbers, no two-byte consumption. The
// cost is that a file using bare '\r' endings (classic Mac OS, pre-2001) counts
// as one line.
//
// Tabs advance the column by one, so columns count CHARACTERS rather than screen
// positions. A caret under a tab-indented line will not sit under the right
// glyph unless whatever prints the diagnostic re-expands tabs - which is what
// GCC and Clang both do.
void Lexer::advance() {
  // The precondition that makes "queries do not move, movers do not answer"
  // safe: tokenize() tests at_end() once per token, so this is only ever
  // reached when there is something to consume.
  assert(!at_end());

  if (peek() == '\n') {
    line_num++;
    col_num = 1;          // 1, not 0 - the first character of a line is column 1
  }
  else {
    col_num++;
  }

  index++;
}

// The character at the cursor, without moving it.
//
// TOTAL: defined at every position, returning '\0' past the end. text[index]
// when index == text.size() is undefined behaviour for a string_view - unlike
// std::string, where indexing at size() is defined to give a null character, and
// unlike C strings, since a string_view carries its extent in a size field and
// has no terminator to rely on.
//
// Totality here is the same move as Eof in TokenKind, one level down: scanning
// code can ask "is the next character a letter?" anywhere, with no guard,
// because the answer at end of input is simply "no". Both skip_trivia() and the
// munch loops depend on it.
char Lexer::peek() const {
  if (at_end()) return '\0';
  return text[index];
}

// ===========================================================================
//  Diagnostics and token construction
// ===========================================================================

// Appends a diagnostic. Does NOT stop anything.
//
// Lexical error recovery is nearly free, which is why scanning continues: token
// boundaries do not depend on the token being valid. The TeX rule says exactly
// where \frobnicate ends, so after reporting it the next token starts in a
// known-good place. A parse error has no such property, which is why parsers
// often do stop early.
void Lexer::error(SourceLocation loc, std::string message) {
  diagnostics.push_back(Diagnostic{
    .severity = Severity::Error,
    .loc = loc,
    .message = std::move(message),
  });
}

const std::vector<Diagnostic>& Lexer::get_diagnostics() const {
  return diagnostics;
}

// The span from a remembered start to the current cursor.
//
// Shared by make_token() and the error paths, so a diagnostic underlines exactly
// the extent the token would have had, and so the one narrowing conversion in
// the lexer lives in one place.
SourceLocation Lexer::span(std::size_t start_index,
                           std::uint32_t start_line,
                           std::uint32_t start_column) const {
  // static_cast, not an implicit conversion: index - start_index is size_t and
  // length is uint32_t. The narrowing is SILENT under -Wall -Wextra (it needs
  // -Wconversion), so the cast is written deliberately to record that truncation
  // at 4.3 billion characters in a single token is an accepted bound - the same
  // bound already accepted for line numbers.
  return SourceLocation{
    .start_line = start_line,
    .start_column = start_column,
    .length = static_cast<std::uint32_t>(index - start_index),
  };
}

// Builds a Token from a remembered start and the current cursor.
//
// The one place Token's three fields are filled, so the slicing and the location
// arithmetic exist once rather than three times.
//
// What makes this correct is the scanner postcondition: the length is derived
// purely from where the cursor ended up, so a scanner that overshoots by one
// produces a token whose text AND length are both one too long, and nothing here
// can detect it.
Token Lexer::make_token(TokenKind kind,
                        std::size_t start_index,
                        std::uint32_t start_line,
                        std::uint32_t start_column) const {

  const std::size_t length = index - start_index;

  return Token{
    // substr's second argument is a COUNT, not an end position - passing the
    // end index would silently produce a lexeme too long by start_index
    // characters, clamped rather than crashing.
    //
    // This allocates nothing: string_view::substr returns another view over the
    // same bytes, which is why a token costs 32 bytes regardless of how long its
    // text is, and why the source buffer must outlive every token.
    .text = text.substr(start_index, length),
    .loc = span(start_index, start_line, start_column),
    .kind = kind,
  };
}

}
