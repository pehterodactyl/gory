#pragma once
#include <string>
#include <string_view>

#include "support/source_location.hpp"

// ===========================================================================
//  Diagnostics - what the compiler says when something is wrong
// ===========================================================================
//  A Diagnostic is DATA, not output. No phase prints anything: each one
//  accumulates diagnostics and hands them back, and the driver - the only
//  component that knows the filename - renders them. That split is what keeps
//  the lexer ignorant of the filesystem, and it is what makes error messages
//  testable: a test can assert "one error, line 1, column 1" without capturing
//  stderr.
//
//  This type lives in support/ at plain rorke:: rather than in rorke::lex
//  because the parser and the type checker will produce the identical thing.
//  Three near-identical diagnostic types, one per phase, is the outcome this
//  placement avoids.
// ===========================================================================

namespace rorke {

// Declared before Diagnostic because Diagnostic has a member of this type; a
// struct member needs a complete type, so the order here is required, not
// stylistic.
//
// Three levels, not the five a production compiler carries:
//
//   Error    - the program is wrong. No output is produced, but compilation
//              continues so that several errors can be reported at once.
//   Warning  - the program is legal and suspect. Compilation succeeds.
//   Note     - NOT standalone. A note belongs to whatever diagnostic precedes
//              it, supplying a second location or a suggestion. That makes the
//              diagnostic list an ordered SEQUENCE, not a bag: anything that
//              sorts or filters it must keep a note adjacent to its parent.
//
// Deliberately absent: Fatal (nothing in the front end is unrecoverable - every
// lexical error is self-delimiting, so scanning always continues) and
// Remark/Ignored (those exist to support per-warning suppression flags, which
// is machinery, not severity).
//
// Adding an enumerator later is cheap: the switches over this type have no
// default case, so -Wswitch names every site that must handle it. Adding a
// FIELD to Diagnostic later is not cheap, which is why severity is here now
// even though only Error is ever constructed at layer 0.
enum class Severity {

  Error,

  Warning,

  Note,

};

// The word a severity prints as, lowercase and without punctuation: "error",
// not "Error:". The conventional diagnostic format is
//
//     file:line:column: error: message
//
// and the driver assembles that line, so baking the colon in here would stop it
// composing the line any other way.
std::string_view severity_name(Severity sev);

// One complaint about one span of source.
//
// An aggregate with no invariant to protect, so a struct with public members
// and no constructor - same shape as Token and SourceLocation.
struct Diagnostic {

  // Defaulted to Error on purpose. This is an aggregate, so it can be
  // default-constructed anywhere, and a garbage Severity is worse than a
  // garbage integer: the switches over it have no default case, so an
  // out-of-range value falls through every one of them. Defaulting to the
  // most severe level means a diagnostic constructed carelessly fails the
  // compile loudly rather than becoming a warning nobody reads.
  Severity severity = Severity::Error;

  // Where to point. start_line/start_column give the caret position and
  // length gives the extent to underline - which is why SourceLocation
  // carries a length even though a Token could recover one from text.size().
  // A Diagnostic has no token to measure.
  SourceLocation loc;

  // std::string, not std::string_view: the text is assembled at the point of
  // error ("unknown command \frobnicate"), so it must own its characters. A
  // view into a temporary would dangle the moment error() returned.
  std::string message;

};

}
