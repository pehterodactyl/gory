#include "sema/print.hpp"

#include <string>
#include <string_view>

#include "support/source_location.hpp"

namespace rorke::sema {

  namespace {

    // One level only - the table is flat, so there is nothing to track a depth
    // for. Two spaces to match the AST dump's indent_width.
    constexpr std::string_view indent = "  ";

    // Duplicated from ast/print.cpp rather than shared. Three lines, and the
    // only two callers are the two dumps; promoting it to support/ would make
    // a header out of a detail that neither phase's contract mentions.
    std::string where(const SourceLocation& loc) {
      return std::to_string(loc.start_line) + ':' + std::to_string(loc.start_column);
    }

  }

  void print_symbols(const SymbolTable& table, std::ostream& out) {

    // Both headers print unconditionally, so an empty namespace shows as a
    // section with no entries rather than vanishing - which keeps "no objects"
    // distinguishable from "the objects section was never reached".
    out << "objects\n";

    // Printed from the DECLARATION, not from the map key, even though the
    // invariant says they are equal. If an entry ever lands under the wrong
    // name the two disagree, and printing the declaration is what lets a
    // golden file notice; printing the key would hide it.
    for (const auto& entry : table.objects()) {
      const ast::ObjectDecl* decl = entry.second;
      out << indent << "object " << decl->name << ' ' << where(decl->loc) << '\n';
    }

    out << "morphisms\n";

    for (const auto& entry : table.morphisms()) {
      const ast::MorphismDecl* decl = entry.second;
      out << indent << "morphism " << decl->name << ' ' << where(decl->loc) << '\n';
    }

  }

}
