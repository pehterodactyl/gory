#include "ir/print.hpp"

#include <string>
#include <variant>

#include "ast/ast.hpp"

namespace rorke::ir {

  namespace {

    constexpr int indent_width = 2;

    std::string indent(int depth) {
      return std::string(static_cast<std::string::size_type>(depth) * indent_width, ' ');
    }

    // Declared above MorphPrinter and defined below it: the visitor's Compose
    // branch calls this, and this constructs the visitor.
    void print_morph(const Morph& m, std::ostream& out, int depth);

    struct MorphPrinter {
      std::ostream& out;
      int depth;

      void operator()(const Generator& n) const {
        out << indent(depth) << "generator " << n.decl->name << '\n';
      }

      void operator()(const Id& n) const {
        out << indent(depth) << "id " << n.obj->name << '\n';
      }

      void operator()(const Compose& n) const {
        out << indent(depth) << "compose\n";
        print_morph(*n.lhs, out, depth + 1);
        print_morph(*n.rhs, out, depth + 1);
      }
    };

    void print_morph(const Morph& m, std::ostream& out, int depth) {
      std::visit(MorphPrinter{out, depth}, m.alt);
    }

  }

  void print_ir(const LoweredProgram& lowered, std::ostream& out) {

    out << "ir\n";

    for (const auto& [decl, morph] : lowered) {
      out << indent(1) << "morphism " << decl->name << '\n';
      print_morph(morph, out, 2);
    }

  }

}
