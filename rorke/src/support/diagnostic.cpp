#include "support/diagnostic.hpp"

#include <cassert>

namespace rorke {

  // Severity -> the word it prints as.
  //
  // Exhaustive switch with NO default case, so that adding an enumerator to
  // Severity makes -Wswitch name this function instead of silently falling
  // through to the error path below. That is the whole reason the convention
  // exists: the compiler maintains the mapping, not the programmer's memory.
  //
  // Returns std::string_view rather than std::string so that printing a
  // diagnostic allocates nothing. String literals have static storage
  // duration, so the view can never dangle.
  std::string_view severity_name(Severity sev) {

    switch(sev) {
      case Severity::Error:
        return "error";
      case Severity::Warning:
        return "warning";
      case Severity::Note:
        return "note";

    }

    // Reached only if an out-of-range value was cast into a Severity, which
    // the type system cannot prevent. The assert aborts in debug builds;
    // the return keeps the release build well-defined, since falling off the
    // end of a non-void function is undefined behaviour and -Wreturn-type
    // would warn about it.
    assert(false && "unhandled Severity");
    return "<invalid>";
  }
}
