#pragma once

#include <ostream>

#include "ir/ir.hpp"

// ===========================================================================
//  Dumping the IR - the lowering phase's only observable output
// ===========================================================================
//  Nothing consumes the IR yet, so a lowered program has nothing to show for
//  itself unless it is printed. This header exists for `--dump-ir`, and the
//  format it produces is lowering's TEST ORACLE in the same sense that
//  ast/print.hpp is the parser's: the golden files compare this text, so
//  anything the dump omits is a property no test can check.
//
//  THE ONE THING IT HAS TO MAKE VISIBLE is UNFOLDING, because that is the
//  whole of what lowering decides. A reference to a defined morphism must not
//  appear in the output at all - it has been replaced by the morphism's body -
//  so there is no `ref` line here, unlike the AST dump. Every leaf is either
//  `generator` or `id`, and seeing `generator g` where the source wrote `h`
//  is the dump confirming that `h`'s definition was expanded.
//
//  NO SPANS, which is the other visible difference from the AST dump. IR nodes
//  hold no SourceLocation (see ir.hpp), so there is nothing to print. This is
//  not an omission to repair later: unfolding copies a body into every
//  reference, so one node can correspond to several places in the file and a
//  single line:column would be a lie rather than a gap.
//
//  WHAT THE FORMAT THEREFORE CANNOT CHECK: that lowering resolved the RIGHT
//  declaration. Two objects cannot share a name - 0005's two namespaces are
//  each a single scope - so printing the name is as good as printing the
//  pointer today. It would stop being so the moment a layer introduces
//  scoping, and the dump would go on passing while meaning something else.
//
//  A FILE OF GENERATORS PRINTS JUST `ir`. lower_program gives a body-less
//  declaration no entry, so the dump of such a file has a root line and
//  nothing under it - the same reason print_ast prints `program` for an empty
//  file, so that "lowered nothing" and "printed nothing" stay distinguishable
//  in a golden file.
//
//  Two spaces per level and a trailing newline on every line, matching
//  ast/print.hpp so the two dumps of one file can be read side by side.
//
//  NOT A PRETTY-PRINTER, and further from one than the AST dump is: the text
//  below does not correspond to any source that could be written, because the
//  source said `h` and the dump says what `h` turned out to be.
// ===========================================================================

namespace rorke::ir {

  // Writes `lowered` to `out`, one node per line, most-indented last.
  //
  // Total: there is no failure mode and nothing to report, for the reason
  // lower_program returns no optional - every pointer in the input was
  // resolved by a check that has already succeeded.
  void print_ir(const LoweredProgram& lowered, std::ostream& out);

}
