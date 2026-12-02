#include "sema/symbol_table.hpp"

namespace rorke::sema {

  const ast::ObjectDecl* SymbolTable::insert_object(const ast::ObjectDecl& decl) {

    // One traversal, not two. insert() already reports whether the key was
    // present AND hands back the element that is there, so a find() before it
    // would search the tree a second time to learn what insert() just told us.
    const auto [it, inserted] = objs.insert({decl.name, &decl});

    return inserted ? nullptr : it->second;
  }

  const ast::MorphismDecl* SymbolTable::insert_morphism(const ast::MorphismDecl& decl) {

    const auto [it, inserted] = morphs.insert({decl.name, &decl});

    return inserted ? nullptr : it->second;
  }

  const ast::ObjectDecl* SymbolTable::lookup_object(const ast::ObjectRef& ref) const {

    const auto it = objs.find(ref.name);

    return it == objs.end() ? nullptr : it->second;
  }

  const ast::MorphismDecl* SymbolTable::lookup_morphism(const ast::MorphRef& ref) const {

    const auto it = morphs.find(ref.name);

    return it == morphs.end() ? nullptr : it->second;
  }

  const SymbolTable::ObjectMap& SymbolTable::objects() const {
    return objs;
  }

  const SymbolTable::MorphismMap& SymbolTable::morphisms() const {
    return morphs;
  }

}
