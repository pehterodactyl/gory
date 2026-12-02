#include "ir/ir.hpp"

#include <memory>
#include <utility>
#include <variant>
#include <vector>

#include "ast/ast.hpp"
#include "sema/symbol_table.hpp"

namespace rorke::ir {

  namespace {

    struct ExprVisitor {
      const sema::SymbolTable& table;

      Morph operator()(const ast::MorphRef& e);
      Morph operator()(const ast::IdMorph& e);
      Morph operator()(const ast::Compose& e);

    };

    struct DeclVisitor {
      LoweredProgram& out;
      const sema::SymbolTable& table;      
  
      void operator()(const ast::ObjectDecl&) const {
        // An object declaration has no body, so there is nothing to lower.
        // Deliberately empty.
      }

      void operator()(const ast::MorphismDecl& decl) const {
        if (decl.body) {
          out.emplace_back(&decl, lower(*decl.body, table));
        }   

      }
    };

    // Both operands are built, never borrowed, so this is always a move into a
    // fresh node. Three callers want it: lowering a `\circ`, and two of
    // combine's branches.
    Morph compose_node(Morph lhs, Morph rhs) {
      return Morph{Compose{std::make_unique<Morph>(std::move(lhs)),
                           std::make_unique<Morph>(std::move(rhs))}};
    }

    // The unfolding step, and the only place in this file where the IR stops
    // mirroring the AST: a reference to a DEFINED morphism becomes that
    // morphism's body, so nothing but a generator survives as a leaf.
    //
    // Mutually recursive with lower, through the visitor above. That cycle is
    // bounded by nothing in this file - only by pass 3 having already rejected
    // the programs for which it would not terminate.
    Morph expander(const ast::MorphRef& ref, const sema::SymbolTable& table) {
      const ast::MorphismDecl* decl = table.lookup_morphism(ref);
      if (decl->body) {
        return lower(*decl->body, table);
      }

      return Morph{Generator{decl}};

    }

    Morph ExprVisitor::operator()(const ast::MorphRef& e) {
      return expander(e, table);
    }

    Morph ExprVisitor::operator()(const ast::IdMorph& e) {

      const ast::ObjectDecl* obj = table.lookup_object(e.object);

      return Morph{Id{obj}};
    }

    Morph ExprVisitor::operator()(const ast::Compose& e) {
      return compose_node(lower(*e.lhs, table), lower(*e.rhs, table));
    }

  }

  Morph lower(const ast::MorphExpr& expr, const sema::SymbolTable& table) {
    ExprVisitor vis{table};
    return std::visit(vis, expr.alt);
  }

  LoweredProgram lower_program(const ast::Program& program,
                               const sema::SymbolTable& table) {

    LoweredProgram pairs;
    DeclVisitor vis{pairs, table};
    for (const ast::Decl& decl : program.decls) {
      std::visit(vis, decl);
    }

    return pairs; 

  }

  namespace {

    struct NormVisitor {

      Morph operator()(const Generator& g) const { return Morph{g}; }
      Morph operator()(const Id& i) const { return Morph{i}; }

      // Children first, which is what lets combine assume both its arguments
      // are normal and so get away with four branches instead of a fixpoint.
      Morph operator()(const Compose& c) const {
        return combine(normalize(*c.lhs), normalize(*c.rhs));
      }

    };

    // `r`'s kind is what selects the rewrite, so `r` is what gets visited.
    // `lhs` is carried as a member and moved out of, which is why these
    // branches are not const.
    struct CombineVisitor {

      Morph lhs;

      // L0-CAT-IDR: f \circ \id_A = f.
      Morph operator()(Id&) {
        return std::move(lhs);
      }

      // The base case: `r` is a single generator, so the chain just grows.
      Morph operator()(Generator& g) {
        return compose_node(std::move(lhs), Morph{g});
      }

      // L0-CAT-ASSOC: h \circ (g \circ f) = (h \circ g) \circ f. `r` was
      // normal, so r.rhs is already a lone generator and only r.lhs needs
      // recursion - which is also the whole termination argument.
      Morph operator()(Compose& c) {
        return compose_node(combine(std::move(lhs), std::move(*c.lhs)),
                            std::move(*c.rhs));
      }

    };

  }

  Morph normalize(const Morph& ism) {
    return std::visit(NormVisitor{}, ism.alt);
  }

  Morph combine(Morph l, Morph r) {

    // L0-CAT-IDL: \id_B \circ f = f. Tested rather than dispatched, because
    // an identity on the left decides the result whatever is on the right -
    // three of the nine cells, one outcome. See cxx-variants-and-visit.md §4
    // for why the nine-cell visitor this replaces could not be written.
    if (std::holds_alternative<Id>(l.alt)) {
      return r;
    }

    CombineVisitor vis{std::move(l)};
    return std::visit(vis, r.alt);
  }

  namespace {

    // PRECONDITION: `other` holds the same alternative as the node being
    // visited, which is why every std::get below is safe. same_tree
    // establishes that with its index check before constructing this, so the
    // guarantee lives in the caller and not here.
    struct SameVisitor {

      const Morph& other;

      bool operator()(const Generator& a) const {
        return a.decl == std::get<Generator>(other.alt).decl;
      }

      bool operator()(const Id& a) const {
        return a.obj == std::get<Id>(other.alt).obj;
      }

      // rhs first: in a normal form it is a lone generator, so this is a
      // pointer comparison that rejects most unequal chains outright, where
      // starting on lhs would walk the whole spine to reach the same answer.
      bool operator()(const Compose& a) const {
        const Compose& b = std::get<Compose>(other.alt);
        return same_tree(*a.rhs, *b.rhs) && same_tree(*a.lhs, *b.lhs);
      }

    };

  }

  bool same_tree(const Morph& a, const Morph& b) {

    if (a.alt.index() != b.alt.index()) {
      return false;
    }

    SameVisitor vis{b};
    return std::visit(vis, a.alt);
  }

  bool same_morphism(const Morph& a, const Morph& b) {
    return same_tree(normalize(a), normalize(b));
  }

}


