#pragma once

#include "lexer/token.hpp"

#include "support/source_location.hpp"
#include "support/diagnostic.hpp"

#include <vector>
#include <cstdint>
#include <cstddef>
#include <optional>
#include <string_view>

// ===========================================================================
//  The lexer - characters in, tokens out
// ===========================================================================
//  Does no I/O. The driver opens the file, produces a buffer, and hands this
//  class a view of it; the lexer never learns the filename. That is what lets
//  every lexer test be a string literal with no filesystem involved, and it is
//  why diagnostics come back as data for the driver to render.
//
//  LIFETIME OBLIGATION, unchecked by the type system: Token::text is a view
//  into the caller's buffer, not a copy. The buffer must outlive every token -
//  which means outliving the parser, the whole tree, and any diagnostic printed
//  at the end of the run.
//
//  SINGLE USE: tokenize() moves the token vector out, so calling it twice gives
//  garbage the second time. One Lexer per source file.
// ===========================================================================

namespace rorke::lex {

  class Lexer {

    // THE CURSOR, IN TWO FORMS. These are not derivable from one another
    // cheaply: recovering a line number from an offset means rescanning the
    // buffer from the start counting newlines. So both are carried and kept in
    // step, and advance() is the only function allowed to move either - which
    // is the entire reason it exists as a named function rather than ++index.
    std::uint32_t line_num;      // 1-based; 0 is SourceLocation's "no location"
    std::uint32_t col_num;       // 1-based, counts CHARACTERS not screen columns
    std::size_t index;           // 0-based offset into text

    std::vector<Token> tokens;
    std::string_view text;       // non-owning; see the lifetime note above
    std::vector<Diagnostic> diagnostics;

  public:
    // explicit, so that a function taking a Lexer cannot silently accept a
    // string literal.
    explicit Lexer(std::string_view source);

    std::optional<std::vector<Token>> tokenize();

    // const, so a driver holding a `const Lexer&` after lexing can still read
    // the diagnostics. By reference so nothing is copied, and const so the
    // caller cannot append to them.
    const std::vector<Diagnostic>& get_diagnostics() const;

  private:
    // --- The floor: nothing below these -----------------------------------
    void advance();              // consume one character, keep both cursors right
    char peek() const;           // current character, or '\0' at end of input
    bool at_end() const;

    // --- Trivia -----------------------------------------------------------
    void skip_trivia();

    // --- Diagnostics ------------------------------------------------------
    // message by value: this is a sink parameter. A caller passing a temporary
    // ("unknown command " + ...) has it moved in for free; the body moves it
    // into the vector, so there is one allocation total. A string_view
    // parameter would force an allocation inside on every call.
    void error(SourceLocation loc, std::string message);

    // --- Token construction -----------------------------------------------
    // The span from a remembered start to the current cursor. Used both for a
    // token's location and for an error's, so a diagnostic always underlines
    // exactly the extent the token would have had, and the narrowing cast to
    // uint32_t exists in exactly one place.
    SourceLocation span(std::size_t start_index,
                        std::uint32_t start_line,
                        std::uint32_t start_column) const;

    Token make_token(TokenKind kind,
                     std::size_t start_index,
                     std::uint32_t start_line,
                     std::uint32_t start_column) const;

    // --- Dispatch and the scanners ----------------------------------------
    // NOT const: every one of these calls advance().
    //
    // Each scanner has the same contract, and all three must honour it or the
    // tokens after them are garbage:
    //
    //   precondition   the cursor is on the first character of a token this
    //                  form can start with - guaranteed by the dispatch, so no
    //                  scanner needs to check
    //   postcondition  the cursor is EXACTLY one past the last character of the
    //                  token. Overshoot and the next token loses its first
    //                  character; undershoot and a spurious token appears.
    //
    // They return std::optional<Token> rather than a Token plus an Invalid
    // kind, so that no enumerator exists which can never legally reach the
    // parser. nullopt means "reported and consumed, push nothing" - it does NOT
    // mean "abort". The abort decision is made once, at the end of tokenize().
    std::optional<Token> next_token();
    std::optional<Token> scan_identifier();
    std::optional<Token> scan_command();
    std::optional<Token> scan_punctuation();

  };

}
