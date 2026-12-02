#include "ast/print.hpp"

#include <string>
#include <variant>

namespace rorke::ast {

  namespace {

    constexpr int indent_width = 2;

    std::string indent(int depth) {
      return std::string(static_cast<std::string::size_type>(depth) * indent_width, ' ');
    }

    std::string where(const SourceLocation& loc) {
      return std::to_string(loc.start_line) + ':' + std::to_string(loc.start_column);
    }

    // Declared above ExprPrinter and defined below it: the visitor's Compose
    // branch calls this, and this constructs the visitor.
    void print_expr(const MorphExpr& expr, std::ostream& out, int depth);

    struct ExprPrinter {
      std::ostream& out;
      int depth;

      void operator()(const MorphRef& e) const {
        out << indent(depth) << "ref " << e.name << ' ' << where(e.loc) << '\n';
      }

      // The span printed is the SUBSCRIPT's, because IdMorph has none of its
      // own - the one node where the location on a line belongs to a child.
      void operator()(const IdMorph& e) const {
        out << indent(depth) << "id " << e.object.name << ' ' << where(e.object.loc) << '\n';
      }

      void operator()(const Compose& e) const {
        out << indent(depth) << "compose " << where(e.loc) << '\n';
        print_expr(*e.lhs, out, depth + 1);
        print_expr(*e.rhs, out, depth + 1);
      }
    };

    void print_expr(const MorphExpr& expr, std::ostream& out, int depth) {
      std::visit(ExprPrinter{out, depth}, expr.alt);
    }

    struct DeclPrinter {
      std::ostream& out;
      int depth;

      void operator()(const ObjectDecl& d) const {
        out << indent(depth) << "object " << d.name << ' ' << where(d.loc) << '\n';
      }

      void operator()(const MorphismDecl& d) const {
        out << indent(depth) << "morphism " << d.name << ' ' << where(d.loc) << '\n';
        out << indent(depth + 1) << "dom " << d.dom.name << ' ' << where(d.dom.loc) << '\n';
        out << indent(depth + 1) << "cod " << d.cod.name << ' ' << where(d.cod.loc) << '\n';

        if (d.body) {
          print_expr(*d.body, out, depth + 1);
        } else {
          out << indent(depth + 1) << "generator\n";
        }
      }
    };

  }

  void print_ast(const Program& prog, std::ostream& out) {

    out << "program\n";

    for (const Decl& d : prog.decls) {
      std::visit(DeclPrinter{out, 1}, d);
    }

  }

}
