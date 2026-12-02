#pragma once

#include <ostream>

#include "ast/ast.hpp"

// ===========================================================================
//  Dumping the tree - the parser's only observable output
// ===========================================================================
//  Rorke generates nothing yet, so a parsed file has nothing to show for
//  itself unless the tree is printed. This header exists for `--dump-ast`, and
//  the format it produces is the parser's TEST ORACLE: the golden files under
//  tests/parse compare this text, so anything the dump omits is a property no
//  test can check.
//
//  THREE THINGS THE FORMAT HAS TO MAKE VISIBLE, because they are what the
//  parser decides and nothing downstream re-derives:
//
//    - NESTING. `f \circ g \circ h` must print differently from the other
//      grouping, or decisions/0002 is untestable. Depth is indentation, two
//      spaces per level.
//
//    - SPANS. Every name carries one and 0005 fixes WHICH token's, so each
//      line ends in line:column. That is what makes "ObjectDecl holds the
//      identifier's span, not the keyword's" a checked claim rather than a
//      comment.
//
//    - ABSENCE. A declaration with no body is a generator (0003, notes §4),
//      which prints as the word `generator` rather than as nothing. Printing
//      nothing would make a generator and a derived morphism differ by a line
//      that is not there, which no reader of a diff would notice.
//
//  WHAT THE FORMAT DOES NOT SHOW: SourceLocation::length. Every line gives a
//  start only. For a node printed beside its name the extent is implied by the
//  name, but Compose has no name, so the width of its `\circ` is the one span
//  property the harness cannot see.
//
//  NOT A PRETTY-PRINTER. This does not emit gory source and is not round-trip
//  anything: `\circ` prints as `compose`, and the nesting the source left
//  implicit is made explicit. A formatter would be a different function with a
//  different obligation.
//
//  Takes an ostream rather than writing to std::cout, so a test can print into
//  an ostringstream and compare a string instead of capturing stdout - the same
//  reason diagnostic.hpp makes diagnostics data and leaves rendering to the
//  driver.
//
//  PER-LAYER COST. Every alternative added to MorphExpr or Decl breaks this
//  file until it is handled, which is the whole point of 0004's closed variant
//  and is why this lives beside ast.hpp. The protection is one-sided, though: a
//  new FIELD on an existing node does not break compilation, so the dump would
//  silently stop describing the tree while every golden file still passed.
// ===========================================================================

namespace rorke::ast {

  // Writes `prog` to `out` as an indented tree, one node per line, with a
  // trailing newline on every line including the last.
  //
  // Total: there is no failure mode and nothing to report. An empty program is
  // legal (notes §1) and prints the single line `program`, so "parsed nothing"
  // and "printed nothing" stay distinguishable in a golden file.
  void print_ast(const Program& prog, std::ostream& out);

}
