#include "sema/check.hpp"

#include <algorithm>
#include <cassert>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace rorke::sema {

  namespace {

    // string_view has no operator+, so every message has to be assembled
    // rather than concatenated. This is also the single place the quoting
    // style is decided, which is what keeps it matching the parser's
    // `found ';'`.
    std::string quoted(std::string_view name) {
      std::string out;
      out.reserve(name.size() + 2);
      out += '\'';
      out += name;
      out += '\'';
      return out;
    }

    // Pass 3's three states. White is never assigned: it is the colour of
    // every node the walk has not reached, and it is what operator[]
    // materialises on a key that is absent - which is correct, and is the
    // reason the zeroth enumerator has to be this one.
    enum class Colour { White, Grey, Black };

  }

  Checker::Checker(const ast::Program& prog) : program(prog) {}

  const std::vector<Diagnostic>& Checker::get_diagnostics() const {
    return diagnostics;
  }

  void Checker::error(SourceLocation loc, std::string message) {
    diagnostics.push_back(Diagnostic{
      .severity = Severity::Error,
      .loc = loc,
      .message = std::move(message),
    });
  }

  void Checker::note(SourceLocation loc, std::string message) {
    diagnostics.push_back(Diagnostic{
      .severity = Severity::Note,
      .loc = loc,
      .message = std::move(message),
    });
  }

  std::optional<SymbolTable> Checker::check() {

    collect_declarations();
    resolve_declarations();
    check_acyclic();
    check_types();

    // Severity, not emptiness: a warning-only run has to succeed and hand back
    // a usable table, so testing !diagnostics.empty() would turn the first
    // warning anyone adds into a failed compile.
    const bool has_err = std::any_of(diagnostics.begin(), diagnostics.end(),
        [](const Diagnostic& d) { return d.severity == Severity::Error; });

    if (has_err) {
      return std::nullopt;
    }

    // std::move because `table` is a MEMBER: implicit move on return applies
    // only to locals, so a bare `return table;` would copy both maps.
    return std::move(table);
  }

  // --- Pass 1: collect ------------------------------------------------------

  struct Checker::DeclCollector {

    Checker& self;

    void operator()(const ast::ObjectDecl& decl) const {
      // Non-null means the insert did NOT happen, and the pointer is the
      // declaration that got there first - which is precisely what the note
      // needs. See symbol_table.hpp on the polarity.
      if (const ast::ObjectDecl* previous = self.table.insert_object(decl)) {
        self.error(decl.loc, "object " + quoted(decl.name) + " is already declared");
        self.note(previous->loc, "previous declaration of " + quoted(decl.name) + " is here");
      }
    }

    // Reaches decl.name and nothing else. dom, cod and the body are all in
    // scope here and must stay untouched: by 0006 the objects they name may be
    // declared further down the file, so there is no table to resolve them
    // against until this pass has finished.
    void operator()(const ast::MorphismDecl& decl) const {
      if (const ast::MorphismDecl* previous = self.table.insert_morphism(decl)) {
        self.error(decl.loc, "morphism " + quoted(decl.name) + " is already declared");
        self.note(previous->loc, "previous declaration of " + quoted(decl.name) + " is here");
      }
    }

  };

  void Checker::collect_declarations() {
    for (const ast::Decl& decl : program.decls) {
      std::visit(DeclCollector{*this}, decl);
    }
  }

  // --- Pass 2: resolve ------------------------------------------------------

  struct Checker::DeclResolver {

    Checker& self;

    void operator()(const ast::ObjectDecl&) const {
      // Nothing to resolve: an object declaration introduces a name and refers
      // to none. Deliberately empty, not unfinished.
    }

    void operator()(const ast::MorphismDecl& decl) const {

      // Two independent lookups, reported at the refs' own spans rather than
      // at the declaration's. ast.hpp requires `morphism f : A \to B;` with
      // neither object declared to underline A and B separately, so neither
      // check may short-circuit the other.
      //
      // The message says "object", not "domain" / "codomain": the role is
      // already carried by which name the caret is under, and keeping it out
      // means one message serves every ObjectRef in the language.
      if (!self.table.lookup_object(decl.dom)) {
        self.error(decl.dom.loc, "object " + quoted(decl.dom.name) + " is not declared");
      }

      if (!self.table.lookup_object(decl.cod)) {
        self.error(decl.cod.loc, "object " + quoted(decl.cod.name) + " is not declared");
      }

      // Absence is a generator (0003), which is legal and ordinary - there is
      // nothing for an else branch to report.
      if (decl.body) {
        self.resolve_expression(*decl.body);
      }
    }

  };

  void Checker::resolve_declarations() {
    for (const ast::Decl& decl : program.decls) {
      std::visit(DeclResolver{*this}, decl);
    }
  }

  struct Checker::ExprResolver {

    Checker& self;

    void operator()(const ast::MorphRef& ref) const {
      if (!self.table.lookup_morphism(ref)) {
        self.error(ref.loc, "morphism " + quoted(ref.name) + " is not declared");
      }
    }

    // An OBJECT lookup inside a morphism expression. `\id_A` names no morphism
    // - nothing declares it, and its subscript resolves in the object table -
    // which is why 0005's distinct ref types matter most right here: a
    // MorphRef would not convert, so the wrong table is a compile error rather
    // than a diagnostic that names the wrong namespace.
    void operator()(const ast::IdMorph& id) const {
      if (!self.table.lookup_object(id.object)) {
        self.error(id.object.loc, "object " + quoted(id.object.name) + " is not declared");
      }
    }

    void operator()(const ast::Compose& comp) const {
      self.resolve_expression(*comp.lhs);
      self.resolve_expression(*comp.rhs);
    }

  };

  void Checker::resolve_expression(const ast::MorphExpr& expr) {
    std::visit(ExprResolver{*this}, expr.alt);
  }

  // --- Pass 3: acyclicity ---------------------------------------------------

  struct Checker::CycleWalk {

    Checker& self;

    // Borrowed above, OWNED here: both of these belong to one run of the pass
    // and die with it.
    //
    // The `{}` on both is load-bearing, not decoration. This is an aggregate,
    // and check_acyclic() builds it as `CycleWalk walk{*this}` - naming the
    // one member that has no sensible default and leaving these two to start
    // empty, which is what the pass wants. Without the initialisers that is a
    // -Wmissing-field-initializers warning on a line that is correct, and the
    // alternatives are worse: spelling `{*this, {}, {}}` at the call site
    // states twice what empty already means, and writing a constructor buys
    // nothing for a type with one caller.
    std::map<const ast::MorphismDecl*, Colour> colour{};

    // One entry per morphism currently open, innermost last. `via` is the
    // reference that led INTO this declaration, which is what the trace notes
    // underline; recording the incoming edge rather than the outgoing one
    // keeps each push a single statement.
    struct Step {
      const ast::MorphismDecl* decl;
      SourceLocation via;
    };

    std::vector<Step> path{};

    struct ExprVisitor {
      CycleWalk& w;
      void operator()(const ast::MorphRef& e) const;
      void operator()(const ast::IdMorph& e) const;
      void operator()(const ast::Compose& e) const;
    };

    void visit_morphism(const ast::MorphismDecl& m, SourceLocation via);
    void report_cycle(const ast::MorphismDecl& target, SourceLocation via);

    void visit_expr(const ast::MorphExpr& e) { std::visit(ExprVisitor{*this}, e.alt); }

    void operator()(const ast::ObjectDecl&) {
      // An object has no body and so no outgoing edges. Deliberately empty.
    }

    // The pass's ENTRY POINT, whose contract differs from visit_morphism's
    // below: this one may be handed a node that a previous search already
    // finished, and must leave it alone. Calling visit_morphism directly would
    // overwrite its Black with Grey and re-walk everything beneath it, which
    // is exactly the sharing that keeps this pass linear.
    //
    // `via` is unused for a root - nothing referred to it - so d.loc goes in
    // as a placeholder that report_cycle can never read.
    void operator()(const ast::MorphismDecl& d) {
      if (colour[&d] == Colour::White) {
        visit_morphism(d, d.loc);
      }
    }

  };

  // Grey on the way in, Black on the way out, with the path pushed and popped
  // at the same two points. The invariant that makes the detection sound: a
  // node is Grey exactly while this call is live on the stack, so "is it Grey"
  // and "is it on the current path" are the same question. Leaving a node Grey
  // after returning would make the next entry point read it as a back edge.
  //
  // PRECONDITION: `m` is White. Both call sites check, because they check
  // different things - see the two comments above.
  void Checker::CycleWalk::visit_morphism(const ast::MorphismDecl& m, SourceLocation via) {

    colour[&m] = Colour::Grey;
    path.push_back(Step{&m, via});

    // A generator has no body and so no edges: it goes straight to Black.
    if (m.body) {
      visit_expr(*m.body);
    }

    path.pop_back();
    colour[&m] = Colour::Black;
  }

  // `target` is the Grey node a reference just pointed back at, and `via` is
  // that reference - the edge closing the loop, which is not yet in `path`.
  void Checker::CycleWalk::report_cycle(const ast::MorphismDecl& target, SourceLocation via) {

    // The cycle is the SUFFIX of the path from target onwards. The prefix
    // merely reaches the cycle: starting at f and finding g -> h -> g, naming
    // f would accuse a declaration that is not in the loop at all.
    const auto start = std::find_if(path.begin(), path.end(),
        [&target](const Step& s) { return s.decl == &target; });

    assert(start != path.end() && "a Grey node must be on the path");

    self.error(target.loc,
        "morphism " + quoted(target.name) + " is defined in terms of itself");

    // Each note is an edge, named by the declarations at both ends and located
    // at the reference that forms it.
    for (auto it = start + 1; it != path.end(); ++it) {
      self.note(it->via,
          quoted((it - 1)->decl->name) + " uses " + quoted(it->decl->name) + " here");
    }

    self.note(via,
        quoted(path.back().decl->name) + " uses " + quoted(target.name) + " here");
  }

  void Checker::CycleWalk::ExprVisitor::operator()(const ast::MorphRef& e) const {

    const ast::MorphismDecl* target = w.self.table.lookup_morphism(e);

    // Undeclared, so there is no node to colour - absence from the TABLE,
    // which is a different question from absence from the colour map. Pass 2
    // has already reported it; treating it as a leaf is what lets one compile
    // report an undeclared name and a cycle elsewhere in the same file.
    if (!target) {
      return;
    }

    switch (w.colour[target]) {
      case Colour::Grey:
        w.report_cycle(*target, e.loc);
        return;
      case Colour::Black:
        // Finished and known acyclic. Returning here rather than re-walking is
        // what collapses the whole pass to O(V+E): without it, a chain of
        // `morphism f1 = f2 \circ f2;` doubles the work at every level and an
        // acyclic thirty-line file takes exponential time.
        return;
      case Colour::White:
        w.visit_morphism(*target, e.loc);
        return;
    }

    assert(false && "unhandled colour");
  }

  void Checker::CycleWalk::ExprVisitor::operator()(const ast::IdMorph&) const {
    // No edge. An identity's one name is an OBJECT, so it contributes nothing
    // to the morphism graph - a leaf, like a generator. Deliberately empty.
  }

  void Checker::CycleWalk::ExprVisitor::operator()(const ast::Compose& e) const {
    w.visit_expr(*e.lhs);
    w.visit_expr(*e.rhs);
  }

  void Checker::check_acyclic() {

    // ONE walk for the whole pass, constructed outside the loop. A fresh
    // CycleWalk per declaration would start each search with an empty colour
    // map, so Black marks would not carry between entry points and the
    // memoisation would be lost.
    CycleWalk walk{*this};

    // program.decls, not the morphism table: the table iterates in name order,
    // which would report the alphabetically-first cycle rather than the first
    // one written. A redeclared morphism appears here as an extra node the
    // table does not hold, which is harmless - every edge lands on a table
    // entry, so no cycle can be invented or missed by walking it.
    for (const ast::Decl& decl : program.decls) {
      std::visit(walk, decl);
    }
  }
  // --- Pass 4: typing -------------------------------------------------------

  struct Checker::TypeWalk {

    Checker& self;

    // The ordered pair of objects that indexes a hom-set - what §5's rules
    // produce and what a declaration claims.
    //
    // INVARIANT: if a Signature exists at all, both pointers are non-null.
    // Every function below returns nullopt rather than a half-built pair, so
    // nothing downstream has to guard a dereference.
    struct Signature {
      const ast::ObjectDecl* dom;
      const ast::ObjectDecl* cod;
    };

    // `'A \to B'`, quoted, for a diagnostic.
    static std::string text(Signature sig);

    std::optional<Signature> declared_signature(const ast::MorphismDecl& decl);
    std::optional<Signature> type_of(const ast::MorphExpr& expr);

    void check_signature(Signature declared, Signature derived,
                         const ast::MorphismDecl& decl);

    struct ExprVisitor {
      TypeWalk& w;
      std::optional<Signature> operator()(const ast::MorphRef& e) const;
      std::optional<Signature> operator()(const ast::IdMorph& e) const;
      std::optional<Signature> operator()(const ast::Compose& e) const;
    };

    void operator()(const ast::ObjectDecl&) {
      // An object declaration makes no claim a body could contradict.
      // Deliberately empty.
    }

    void operator()(const ast::MorphismDecl& d);

  };

  // Trailing return types below wherever Signature appears in a return type,
  // because the name is only in scope AFTER the declarator-id has named the
  // class. The alternative is spelling
  // std::optional<Checker::TypeWalk::Signature> in five leading positions.

  std::string Checker::TypeWalk::text(Signature sig) {
    std::string out(sig.dom->name);
    out += " \\to ";
    out += sig.cod->name;
    return quoted(out);
  }

  // SILENT on failure. Pass 2 already reported both of these, at the refs' own
  // spans; repeating it here would double every signature error in the file.
  auto Checker::TypeWalk::declared_signature(const ast::MorphismDecl& decl)
      -> std::optional<Signature> {

    const ast::ObjectDecl* dom = self.table.lookup_object(decl.dom);
    const ast::ObjectDecl* cod = self.table.lookup_object(decl.cod);

    if (!dom || !cod) {
      return std::nullopt;
    }

    return Signature{dom, cod};
  }

  auto Checker::TypeWalk::type_of(const ast::MorphExpr& expr)
      -> std::optional<Signature> {
    return std::visit(ExprVisitor{*this}, expr.alt);
  }

  void Checker::TypeWalk::check_signature(Signature declared, Signature derived,
                                          const ast::MorphismDecl& decl) {

    if (declared.dom == derived.dom && declared.cod == derived.cod) {
      return;
    }

    // ONE diagnostic naming both pairs, rather than one per disagreeing end.
    // A mismatch is a property of the pair against the pair - `morphism f : B
    // \to C = g;` with g : A \to B is one wrong line, not two - so no object is
    // singled out as the one at fault and the anchor is the declared name, as
    // in report_cycle. This is the one place in sema where two independent
    // comparisons deliberately do NOT become two diagnostics, unlike
    // DeclResolver's dom and cod lookups.
    self.error(decl.loc, "morphism " + quoted(decl.name) + " is declared " +
        text(declared) + " but its body is " + text(derived));
  }

  void Checker::TypeWalk::operator()(const ast::MorphismDecl& d) {

    // A generator. 0003 gives it a signature regardless, and there is nothing
    // to check that signature against - most declarations leave here, before
    // either lookup is paid for.
    if (!d.body) {
      return;
    }

    const std::optional<Signature> declared = declared_signature(d);

    // Derived UNCONDITIONALLY, even when the declared side came back empty.
    // Returning early on a null `declared` would hide a real mismatch inside
    // the body behind an unrelated undeclared object in the signature.
    const std::optional<Signature> derived = type_of(*d.body);

    if (declared && derived) {
      check_signature(*declared, *derived, d);
    }
  }

  auto Checker::TypeWalk::ExprVisitor::operator()(const ast::MorphRef& e) const
      -> std::optional<Signature> {

    const ast::MorphismDecl* decl = w.self.table.lookup_morphism(e);

    // Pass 2 reported this at e.loc already. Silence here is what lets one
    // compile report an undeclared name and a type error elsewhere.
    if (!decl) {
      return std::nullopt;
    }

    // The DECLARED signature of the referent, never its body's derived one.
    // That is what 0003 buys: this never recurses into another declaration, so
    // pass 4 needs no colour map, terminates on the very programs pass 3
    // rejects, and checks each declaration in total isolation.
    return w.declared_signature(*decl);
  }

  auto Checker::TypeWalk::ExprVisitor::operator()(const ast::IdMorph& e) const
      -> std::optional<Signature> {

    const ast::ObjectDecl* obj = w.self.table.lookup_object(e.object);

    if (!obj) {
      return std::nullopt;
    }

    return Signature{obj, obj};
  }

  auto Checker::TypeWalk::ExprVisitor::operator()(const ast::Compose& e) const
      -> std::optional<Signature> {

    // Both sides derived before either is tested, so a mismatch under the left
    // operand cannot hide one under the right.
    const std::optional<Signature> lhs = w.type_of(*e.lhs);
    const std::optional<Signature> rhs = w.type_of(*e.rhs);

    if (!lhs || !rhs) {
      return std::nullopt;
    }

    // `g \circ f` is "f then g" (§1: composition is Hom(B,C) x Hom(A,B) ->
    // Hom(A,C)), so lhs is the operand that RECEIVES. The join is between the
    // two inner ends and the result keeps the two outer ones, which means each
    // of the four fields appears exactly once below - the check that this is
    // not written backwards.
    if (rhs->cod != lhs->dom) {
      w.self.error(e.loc, "cannot compose: left operand has domain " +
          quoted(lhs->dom->name) + ", right operand has codomain " +
          quoted(rhs->cod->name));
      return std::nullopt;
    }

    return Signature{rhs->dom, lhs->cod};
  }

  void Checker::check_types() {

    // Constructed once for symmetry with the pass above, NOT for its reason:
    // TypeWalk carries no state beyond the Checker, because 0003 leaves pass
    // 4's declaration graph with no edges. There is nothing to memoise and
    // nothing to carry between declarations.
    TypeWalk walk{*this};

    for (const ast::Decl& decl : program.decls) {
      std::visit(walk, decl);
    }
  }

}
