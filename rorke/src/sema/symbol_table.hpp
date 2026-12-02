#pragma once

#include <map>
#include <string_view>

#include "ast/ast.hpp"

// ===========================================================================
//  The symbol table - which names a program declares, and where
// ===========================================================================
//  Built by sema's first pass and consulted by every pass after it. It answers
//  exactly two questions - "is this name declared?" and "which declaration is
//  it?" - and deliberately answers nothing else: it does not know what a type
//  is, does not hold diagnostics, and never reports anything. A collision is
//  returned to the caller as data, because only the caller knows how to phrase
//  the error and the table has no diagnostic list to push onto.
//
//  TWO MAPS, ONE PER NAMESPACE, because 0005 puts the namespace in the TYPE of
//  a name use rather than in a tag beside it. The two namespaces are
//  independent, so this is a legal program:
//
//      object A;
//      morphism A : A \to A;
//
//  A single container would need a discriminator field to permit that, which
//  would put the namespace back into a value - exactly what 0005 removed. Two
//  maps make the namespace a property of WHICH FUNCTION you called, so asking
//  the object table about a morphism name is not a mistake you can express.
//
//  THE VALUES ARE POINTERS INTO THE AST, not copies. Three reasons, in order
//  of how much they matter:
//
//    - The pointer IS the declaration's identity. §5 asks whether the cod of
//      one morphism is the same object as the dom of another, and with
//      pointers that is one comparison that stays correct no matter what
//      naming rules later layers add. With copies it would be a name
//      comparison, and two copies could drift apart.
//
//    - A diagnostic needs the ORIGINAL location. "previous declaration of 'A'
//      is here" underlines the first declaration, so the entry has to be
//      something that remembers where it was written - which a bare
//      string_view key cannot.
//
//    - Copying would buy no independence anyway. ObjectDecl::name is itself a
//      string_view into the source buffer, so a copied declaration still views
//      the source; owning the names outright would mean changing the AST to
//      std::string and undoing the lexer's zero-copy design.
//
//  THIS TYPE IS THEREFORE A VIEW, and the lifetime chain is
//
//      source buffer  >  ast::Program  >  SymbolTable
//
//  Each must outlive the next. In practice the driver holds all three as
//  locals in that order, so reverse destruction order enforces it for free -
//  but it means a SymbolTable must never be stored anywhere that outlives the
//  Program it was built from, and that nothing may MUTATE Program::decls after
//  the table exists. Appending to that vector can reallocate, and every
//  pointer in here would dangle.
//
//  A CLASS, where Token, SourceLocation and Diagnostic are transparent
//  structs. Those three are records whose fields are the whole content and
//  which any reader may inspect. This has an invariant to protect: the key of
//  every entry equals that entry's own decl->name. Exposing the maps would let
//  a caller insert under a key that disagrees with the declaration it points
//  at, after which lookup and diagnostics would report different names for the
//  same symbol. Four functions are all the access anyone needs, and all four
//  maintain the invariant by construction.
//
//  std::map RATHER THAN unordered_map. At the scale of a .gry file the
//  difference is unmeasurable - a few hundred entries at the very most, with
//  the tree likely to win on cache behaviour below about a hundred. The reason
//  to choose the ordered one is that if anything ever DOES iterate a table,
//  its order will be reproducible across runs and platforms rather than
//  dependent on the hash. The rule everywhere in sema is "iterate the AST,
//  consult the table", so that ordering should stay invisible; std::map makes
//  it harmless rather than merely unused.
//
//  ITERATION IS READ-ONLY AND EXISTS FOR ONE CALLER: sema/print.hpp, which
//  renders the table for --dump-symbols. Every pass walks program.decls and
//  only ever QUERIES this type, so nothing in the compiler proper iterates;
//  the dump is the exception because its whole job is to answer "what names
//  exist". The accessors hand out const references, so the invariant above
//  stays safe - a caller can read every entry and insert none. The next real
//  users will be unused-symbol warnings and did-you-mean suggestions, both of
//  which ask the same question.
//
//  DELIBERATELY ABSENT:
//
//    - Any mutable access, and size(). A caller that wants a count can ask the
//      map it was handed; nothing needs one yet.
//    - Removal. Names are declared once and live for the whole translation
//      unit; there are no scopes at layer 0 and so nothing ever leaves.
//    - Any notion of definedness. A generator is declared with no body (0003),
//      so "declared" and "defined" will be different questions once §5 exists.
//      This type only ever answers the first.
// ===========================================================================

namespace rorke::sema {

  class SymbolTable {

    // Keyed by the declared name, valued by the declaration that introduced
    // it. INVARIANT: for every entry, the key compares equal to
    // entry.second->name. The insert functions below are the only writers and
    // both take the key from the declaration itself, so the two cannot
    // disagree.
    //
    // The keys are string_views into the source buffer and compare by CONTENT,
    // not by address - two separate occurrences of `A` in the file are two
    // distinct views that collide correctly.
    std::map<std::string_view, const ast::ObjectDecl*> objs;

    std::map<std::string_view, const ast::MorphismDecl*> morphs;

  public:

    // Records `decl` as the declaration of its name.
    //
    // RETURNS NULL ON SUCCESS. The polarity is unusual and worth reading
    // twice: a null return means the name was new and went in, and a non-null
    // return means the name was already present and the pointer is the
    // declaration that got there FIRST. The caller wants that pointer, because
    // the redeclaration diagnostic needs the original's location for its note,
    // so returning a bool would throw away the one thing the error needs.
    //
    // THE FIRST DECLARATION WINS; a collision leaves the table untouched. That
    // choice is what stops a redeclaration from cascading: after
    // `object A; object A;` the table holds exactly one A, so every later
    // reference to A resolves exactly as it would have in a correct program,
    // and the duplicate behaves as though it was never written. Resolution is
    // therefore well-defined on an already-erroneous program, which is what
    // lets one compile report the redeclaration AND every undeclared name
    // instead of stopping at the first.
    //
    // Stores &decl, so `decl` must live in the Program this table is built
    // from - never a temporary, and never a local copy.
    [[nodiscard]] const ast::ObjectDecl* insert_object(const ast::ObjectDecl& decl);

    [[nodiscard]] const ast::MorphismDecl* insert_morphism(const ast::MorphismDecl& decl);

    // Finds the declaration of `ref`'s name, or null if there is none.
    //
    // Takes an ObjectRef rather than a string_view so that the namespace is
    // checked by the compiler: a MorphRef will not convert, so resolving a
    // morphism name in the object table is a compile error rather than a
    // diagnostic that lies.
    //
    // CONST, and not only because it reads. A non-const lookup could be
    // written with objs[ref.name], which on a missing key INSERTS a
    // default-constructed null pointer - so reporting "A is not declared"
    // would leave A declared, as null, and the next lookup would succeed and
    // hand back a pointer nobody may dereference. const makes that mistake
    // fail to compile. at() is also avoided: it throws on the single most
    // common thing a user does wrong, and an undeclared name deserves a
    // diagnostic rather than an exception.
    [[nodiscard]] const ast::ObjectDecl* lookup_object(const ast::ObjectRef& ref) const;

    [[nodiscard]] const ast::MorphismDecl* lookup_morphism(const ast::MorphRef& ref) const;

    // Named so that the two map types are spelled once. The printer has to
    // write these types down, and without an alias it would be repeating a
    // declaration that must then be kept in step with the members above.
    using ObjectMap = std::map<std::string_view, const ast::ObjectDecl*>;
    using MorphismMap = std::map<std::string_view, const ast::MorphismDecl*>;

    // Read-only views of the two namespaces, for the dump and nothing else.
    //
    // ORDER IS NAME ORDER, not source order, because that is how the
    // underlying map iterates. This is the ONE place the container's choice
    // becomes observable, and it is why that choice was std::map: an ordered
    // tree makes the dump reproducible across runs, platforms and library
    // versions, where a hash table's order is none of those things and would
    // make a golden file meaningless.
    [[nodiscard]] const ObjectMap& objects() const;
    [[nodiscard]] const MorphismMap& morphisms() const;

  };

}
