#pragma once
#include <optional>
#include <string_view>
#include "support/source_location.hpp"

// ===========================================================================
//  Tokens - the vocabulary shared by the lexer and the parser
// ===========================================================================
//  This header declares the boundary between the two halves of the front end.
//  Below it everything is characters; above it nothing is. The lexer answers
//  "what kind of thing is this stretch of text?", the parser answers "what
//  structure do these kinds form?", and TokenKind is the alphabet they agree
//  on.
//
//  TokenKind enumerates exactly the TERMINALS of the grammar in
//  docs/spec/grammar.md: every quoted string in a production corresponds to
//  one enumerator here, and every enumerator appears quoted in some
//  production. Eof is the single deliberate exception - it marks exhaustion of
//  the input rather than any symbol a programmer can type, so it has no
//  spelling in the grammar at all.
//
//  Two things live deliberately elsewhere:
//
//    - SPELLINGS. The text of each token is not stored here. A kind is a
//      category; the characters that produce it belong to the lexer's lookup
//      tables, and the characters to print in an error message belong to a
//      separate spelling accessor. Keeping them apart is what lets this file
//      stay a flat enumeration with no data.
//
//    - MEANING. Nothing here knows that Circ composes anything. That arrives
//      in the type checker, two phases later. A token kind is a syntactic
//      category and nothing more.
// ===========================================================================

namespace rorke::lex {

// Every terminal of layer 0, grouped by how the lexer recognises it. The
// grouping is documentation only - the enumerators are an unordered set as far
// as the language is concerned - but it mirrors the three distinct scanning
// mechanisms the lexer needs, so it is worth preserving as the set grows.
//
// Scoped (enum class) rather than a plain enum, so the enumerators do not leak
// into the enclosing namespace and cannot implicitly convert to int. The cost
// is qualification at every use site; `using enum TokenKind;` inside a function
// body buys that back locally where a switch would otherwise be noisy.
//
// LAYER 0 ONLY. The absences below are deliberate, not oversights: each one
// arrives with the construct that needs it, so the token set stays an honest
// reflection of what the language can currently say.
//
//    Comma, LAngle, RAngle, numerals, Times   layer 1, with products
//    Plus, LBracket, RBracket                 layer 2, with coproducts
//    Curry, Eval, Caret                       layer 3, with exponentials
//
enum class TokenKind {
  // --- Keywords: plaintext, closed set -------------------------------------
  // Declaration syntax rather than notation. Mathematics has no symbol for
  // the act of declaring - in a paper that layer is prose - so these are
  // ordinary words rather than TeX commands.
  Object,
  Morphism,

  // --- Commands: backslash-led, closed set ---------------------------------
  // The notation proper. Scanned by TeX's control-word rule (a backslash
  // followed by a maximal run of letters) and looked up in a closed table; a
  // word that misses the table is a hard lexical error, never an identifier.
  // That asymmetry against plaintext words below is the sigil property: the
  // backslash partitions the vocabulary into language and user, so a user name
  // can never collide with a primitive.
  Circ,       // composition, in mathematical order: g then f means f first
  To,         // the object-level arrow in a signature, NOT \mapsto - this
              // language is point-free and has no elements to map
  Identity,   // the identity family; always written with an explicit index

  // --- Punctuation: single characters ---------------------------------------
  // Named after the symbol rather than its grammatical role. A role name such
  // as Terminator or SignatureSep would read nicely and be wrong in principle:
  // a token's kind must not presuppose its job, because the parser decides the
  // job and a character may serve more than one of them later.
  Semicolon,
  Colon,
  Equals,
  Underscore, // subscript marker; subscripts are always braced, so this is
              // always followed by LBrace
  LBrace,
  RBrace,

  // --- Lexical classes ------------------------------------------------------
  // One kind standing for infinitely many spellings. Two identifiers share a
  // kind because no parse decision turns on which one it is - the text matters
  // to name resolution, later, but not to the shape of the tree.
  Identifier,

  // --- End of input ---------------------------------------------------------
  // Not a symbol of the language. It exists so the token stream is uniform:
  // there is always a next token, so the parser's lookahead is total and
  // "while the next token is not Eof" replaces asking the lexer whether it has
  // run dry. It also gives a diagnostic somewhere to point when a file ends
  // mid-declaration.
  Eof,

};

// The kind's own NAME, for token dumps and diagnostics: Semicolon maps to
// "Semicolon", not to ";". The spelling is a different question with a
// different answer, and conflating them produces errors that read
// "expected Semicolon" instead of "expected ';'".
//
// Returns a view of a string literal, which has static storage duration and
// so cannot dangle. Implemented as an exhaustive switch with no default case,
// so that adding an enumerator makes -Wswitch name this function rather than
// silently producing a wrong label.
std::string_view token_kind_name(TokenKind tok);

// The kind as a DIAGNOSTIC refers to it: Semicolon maps to "';'", Circ to
// "'\circ'", Identifier to "an identifier". The counterpart to the function
// above - that one names the enumerator for a token dump, this one names the
// thing for a human - and the accessor the header's opening note promised when
// it said the characters to print in an error message live apart from the kind.
//
// THE QUOTES ARE PART OF THE RESULT, and that is the one real decision here.
// Two kinds have no spelling to quote: Identifier stands for infinitely many,
// and Eof is not a symbol anybody can type. Returning "identifier" and letting
// the caller add quotes would produce `expected 'an identifier'`, so the
// quoting cannot live at the call site. Carrying it here means every message
// composes by concatenation and reads correctly for all three cases:
//
//     "expected " + token_kind_spelling(Semicolon)    expected ';'
//     "expected " + token_kind_spelling(Identifier)   expected an identifier
//     ", found "  + token_kind_spelling(Eof)          , found end of input
//
// The cost is that the name overpromises slightly - this is not purely a
// spelling, it is a spelling wrapped for prose - and a caller wanting the bare
// characters for some other purpose cannot use it.
//
// Returns a view of a string literal, so it cannot dangle. An exhaustive switch
// with no default case, like token_kind_name, so adding an enumerator makes
// -Wswitch name this function rather than silently omitting a spelling.
//
// SPELLINGS ARE WRITTEN DOWN TWICE, DELIBERATELY. This function maps
// kind -> spelling; keyword_or_identifier, command and punctuation below map
// spelling -> kind. The compiler itself does nothing to make the two directions
// agree, and -Wswitch cannot help: it catches a MISSING case, never a wrong
// string. Renaming a primitive - `\id` to `\identity`, say - therefore means
// editing the table below AND the switch behind this declaration, and getting
// it half right produces a compiler that rejects the old spelling while its
// diagnostics still demand it.
//
// A TEST CLOSES IT: tests/unit/token_roundtrip.cpp strips the quotes off every
// kind's spelling, feeds it back through whichever of the three lookups the
// spelling's own shape selects, and requires the same kind out. Divergence in
// either direction fails `make test` by name. That test also pins down the
// quoting rule above, since it asserts that a kind carries quotes exactly when
// it has one spelling to quote.
//
// So the duplication is now LOUD rather than silent, which was the cheap half
// of the fix. The other way out is still open and still better: one
// {kind, spelling} table that both directions consult, which would make
// divergence impossible rather than merely detected. Worth doing when the
// table outgrows four spellings per direction, and no earlier - the test costs
// nothing and needs no restructuring, which is why it came first.
std::string_view token_kind_spelling(TokenKind tok);

// --- Spelling -> kind: the three lookups the scanners need -----------------
//
// token_kind_name above maps kind -> spelling, for printing. These map
// spelling -> kind, for lexing. Same table conceptually, opposite direction.
//
// The opposite direction is token_kind_spelling, not token_kind_name - names
// are enumerator spellings and these are source spellings. Any edit to a key
// below has to be mirrored there, and tests/unit/token_roundtrip.cpp is what
// catches it when it is not; see the note on that declaration for why the
// compiler itself still does not enforce it.
//
// They are three functions rather than one because the three categories differ
// in whether the lookup is TOTAL, and the return type is where that shows:
//
//   words        every run of letters has an answer, because "not a keyword"
//                means Identifier. Total, so a plain TokenKind.
//   commands     \frobnicate has no answer, and there is deliberately no
//                generic "some command" kind. Partial, so an optional.
//   punctuation  '@' has no answer. Partial, so an optional.
//
// None of them reports anything. A lookup is a pure function over text - it has
// no source location and no diagnostics vector - so it can only say "no match",
// and the SCANNER turns that into a Diagnostic. Classification and reporting are
// separate jobs, which is also what keeps these three unit-testable with no
// Lexer in existence.

// A munched run of letters: Object, Morphism, or Identifier.
//
// This is why the language needs no reserved-word machinery. A keyword is an
// identifier that happens to be in a table, so the scanner munches the whole
// word first (maximal munch) and asks afterwards - which is also why
// `objectify` is one identifier rather than `object` followed by `ify`.
//
// The comparison is byte-exact, so `Object` is an identifier and `object
// Object ;` is legal. Case matters for a deeper reason too: the spellings are
// TeX, and TeX is case-sensitive because case carries mathematical meaning
// (\gamma and \Gamma are different symbols). Case-folding would collapse two
// distinct notations at the first layer that uses both.
TokenKind keyword_or_identifier(std::string_view lexeme);

// A control word INCLUDING its leading backslash, or nullopt if the table has
// no such command.
//
// The keys use raw string literals - R"(\to)" - as a blanket rule, because the
// escaped form is a trap with no warning: "\\circ" missing a backslash gives
// `circ` and warns, but "\to" is a TAB followed by 'o', "\times" likewise, and
// "\rangle" is a carriage return. All three compile clean and pass -Wall, and
// then silently never match. Raw strings do no escape processing at all.
std::optional<TokenKind> command(std::string_view lexeme);

// A single punctuation character, or nullopt if it is not punctuation at all.
//
// Takes a char rather than a lexeme because every punctuation token in this
// language is exactly one character - there are no multi-character operators,
// so there is nothing to munch.
std::optional<TokenKind> punctuation(char c);

  struct Token {

    std::string_view text;
    SourceLocation loc;
    TokenKind kind = TokenKind::Eof;

  };

}
