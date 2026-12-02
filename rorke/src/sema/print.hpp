#pragma once

#include <ostream>

#include "sema/symbol_table.hpp"

// ===========================================================================
//  Dumping the symbol table - sema's only observable output on success
// ===========================================================================
//  A program that checks cleanly produces nothing: no diagnostics, no code,
//  nothing to compare. That makes "nothing went wrong" the entire signal, and
//  a suite built on it can only ever test the error cases. This header exists
//  for --dump-symbols so that tests/sema has an oracle of its own, the same
//  role ast/print.hpp plays for the parser - and for the same reason, anything
//  this dump omits is a property no golden file can check.
//
//  ITS OWN SUITE, not tests/parse's. tests/sema could have been given the
//  --dump-ast flag instead, costing no new code, but then every sema golden
//  would contain a tree and a change to the AST dump format would break both
//  suites at once. Separating them is the same argument the Makefile already
//  makes for keeping the lexer's goldens away from the parser's.
//
//  TWO THINGS THIS MAKES VISIBLE that diagnostics cannot:
//
//    - WHICH NAMESPACE a name landed in. `object A; morphism A : A \to A;` is
//      a legal program with one name in each table (0005), and the only way to
//      observe that it is not one name in one table is to print both.
//
//    - WHICH DECLARATION WON a collision. On a redeclaration the table keeps
//      the first and discards the rest, and the printed location is what makes
//      "the first" a checked claim rather than a comment. The redeclaration
//      note hints at it, but a note is a message about an error; this is the
//      state the rest of the compiler will actually consult.
//
//  NAME ORDER, NOT SOURCE ORDER. The two sections iterate their maps, so they
//  come out sorted by name. That is deliberate and is the payoff for choosing
//  std::map: an ordered tree makes this reproducible everywhere, while a hash
//  table's order would differ by platform and library version and so could not
//  be frozen in a file. It also means this dump is NOT a record of what the
//  user wrote - the AST dump is that - but of what the table holds.
//
//  WHAT IT DOES NOT SHOW: signatures and bodies. The table maps a name to the
//  declaration that introduced it, and nothing else; dom, cod and the body all
//  belong to the AST and are already in tests/parse's goldens. Printing them
//  here would duplicate that and make this file break whenever the tree does.
//  It also shows no notion of definedness - a generator and a defined morphism
//  are indistinguishable here, because 0003 makes both of them declared, and
//  the difference lives in the AST node rather than in the table.
//
//  AN EMPTY TABLE PRINTS ITS HEADER LINES AND NOTHING ELSE, so "checked a file
//  that declares nothing" stays distinguishable from "printed nothing at all".
//  Same reason print_ast emits the bare `program` line for the empty program,
//  which notes §1 says is legal.
//
//  Takes an ostream rather than writing to std::cout, so a test can render
//  into an ostringstream and compare a string instead of capturing stdout.
//
//  PER-LAYER COST. Unlike ast/print.hpp, nothing here breaks when the AST
//  grows an alternative: this walks two maps, not a variant, so a new
//  declaration form at a later layer would need a new SECTION added by hand
//  and the compiler would not ask for it. If layer 1 adds a third namespace,
//  this file is on the list of places that must be edited deliberately.
// ===========================================================================

namespace rorke::sema {

  // Writes `table` to `out` as two sections, objects then morphisms, one
  // symbol per line with a trailing newline on every line including the last.
  //
  // Total: there is nothing to fail and nothing to report.
  void print_symbols(const SymbolTable& table, std::ostream& out);

}
