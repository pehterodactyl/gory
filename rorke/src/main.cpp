#include <fstream>
#include <sstream>
#include <string>
#include <optional>
#include <iostream>
#include <vector>

#include <string_view>
#include <utility>

#include "lexer/lexer.hpp"
#include "lexer/token.hpp"
#include "parse/parser.hpp"
#include "ast/print.hpp"
#include "ir/ir.hpp"
#include "ir/print.hpp"
#include "sema/check.hpp"
#include "sema/print.hpp"
#include "support/diagnostic.hpp"

using namespace rorke;

enum class DumpMode {None, Tokens, Ast, Symbols, Ir, Normal};

// ===========================================================================
//  Source loading
// ===========================================================================

// Reads an entire file into one string, or nullopt if it could not be opened.
//
// Whole-file rather than line-by-line because the buffer this returns IS the
// compiler's source of truth: every Token::text is a string_view into it and
// every Diagnostic span is an offset within it, so nothing may be read
// incrementally and discarded. It also forces a lifetime rule on the caller -
// the buffer has to be a named local that outlives the lexer, never a
// temporary fed straight into the constructor.
//
// THE EMPTY FILE IS A LEGAL PROGRAM. It is the empty signature: zero objects
// and zero morphisms, a category with nothing in it. That is why the failure
// signal is nullopt and not the empty string, and it is also why the stream
// state is deliberately NOT tested after the slurp below. Inserting a
// streambuf that yields no characters sets failbit on the destination, so a
// perfectly readable empty file leaves ss in a "failed" state with a correct
// empty result sitting in it. If a check is ever wanted here it must be
// ss.bad(), which means the insertion genuinely broke; !ss and ss.fail() both
// fold the legal empty program in with real errors.
//
// What this route cannot detect is a read that dies PARTWAY through.
// operator<<(streambuf*) drains the buffer directly and never touches file's
// own flags, and a filebuf that fails to refill reports end-of-input rather
// than an error, so a truncated read is indistinguishable from a short file.
// It would surface later as a lexical or parse error instead of an I/O one.
// Tightening that means comparing the result's length against
// std::filesystem::file_size.
//
// Assumes the platform does not rewrite bytes on the way in: opened in text
// mode, a Windows runtime collapses CRLF to LF during the read, which would
// shift every column the lexer reports after a line break.
std::optional<std::string> read_file(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file) {
      return std::nullopt;
    }

    std::ostringstream ss;
    ss << file.rdbuf(); // Dump the whole file buffer into the stream
    return ss.str();
}

// The driver is the only component that knows the filename, which is why
// diagnostics come back as data and are rendered here rather than printed by
// the phase that found the problem.
void print_diagnostics(std::string_view path, const std::vector<Diagnostic>& diags) {

  for (const Diagnostic& d : diags) {
    std::cerr << path << ':' << d.loc.start_line << ':' << d.loc.start_column
          << ": " << severity_name(d.severity) << ": " << d.message << '\n';
  }

}

void print_tokens(const std::vector<lex::Token>& tokens) {

  for (const lex::Token& t : tokens) {
    std::cout << t.loc.start_line << ':' << t.loc.start_column << ' '
          << lex::token_kind_name(t.kind) << ' '
          << '"' << t.text << '"' << '\n';
  }

}

int main(int argc, char** argv) {

  if (argc != 2 && argc != 3) {
    std::cerr << "usage: rorke [--dump-tokens|--dump-ast|--dump-symbols|--dump-ir"
                 "|--dump-normal] <file>\n";
    return 1;
  }

  // An unrecognised flag is REJECTED rather than ignored: falling through to
  // DumpMode::None would make `rorke --dump-tokns f.gry` print nothing, which
  // is exactly what a successful compile looks like.
  DumpMode md = DumpMode::None;
  const char* path = argv[1];

  if (argc == 3) {
    const std::string_view flag = argv[1];
    if (flag == "--dump-tokens") {
      md = DumpMode::Tokens;
    }
    else if (flag == "--dump-ast") {
      md = DumpMode::Ast;
    }
    else if (flag == "--dump-symbols") {
      md = DumpMode::Symbols;
    }
    else if (flag == "--dump-ir") {
      md = DumpMode::Ir;
    }
    else if (flag == "--dump-normal") {
      md = DumpMode::Normal;
    }
    else {
      std::cerr << "error: invalid flag '" << argv[1] << "'\n";
      std::cerr << "usage: rorke [--dump-tokens|--dump-ast|--dump-symbols|--dump-ir"
                 "|--dump-normal] <file>\n";
      return 1;
    }
    path = argv[2];
  }

  std::optional<std::string> source = read_file(path);
  if (!source) {
    std::cerr << "error: cannot open '" << path << "'\n";
    return 1;
  }

  lex::Lexer lx(*source);
  std::optional<std::vector<lex::Token>> tokens = lx.tokenize();

  print_diagnostics(path, lx.get_diagnostics());

  if (!tokens) {
    return 1;
  }

  // Before the Parser is constructed, not after: the constructor takes the
  // vector by value and moves from it, so dumping afterwards would print an
  // empty token stream.
  if (md == DumpMode::Tokens) {
    print_tokens(*tokens);
  }

  parse::Parser prs(std::move(*tokens));
  std::optional<ast::Program> prog = prs.parse_program();

  print_diagnostics(path, prs.get_diagnostics());

  if (!prog) {
    return 1;
  }

  if (md == DumpMode::Ast) {
    ast::print_ast(*prog, std::cout);
  }

  // Semantic analysis runs AFTER the tree is dumped, so --dump-ast still
  // describes a file that parses but does not check. Same arrangement as the
  // token dump above: each phase's output is produced whether or not the next
  // phase succeeds, which is what lets a failing case be inspected at the
  // layer below the failure.
  sema::Checker chk(*prog);
  std::optional<sema::SymbolTable> symbols = chk.check();

  print_diagnostics(path, chk.get_diagnostics());

  if (!symbols) {
    return 1;
  }

  // Only reachable when the check succeeded, so there is no partial table to
  // print: check() returns nullopt rather than a half-filled one.
  //
  // `symbols` must not outlive `prog`, which must not outlive `source` - the
  // table holds pointers into the tree and views into the buffer. Declaring
  // all three as locals in this order is what enforces it, since locals are
  // destroyed in reverse.
  if (md == DumpMode::Symbols) {
    sema::print_symbols(*symbols, std::cout);
  }

  // THE ONE DUMP THAT IS NOT UNIFORM WITH THE OTHERS. The three above print
  // something an earlier phase already produced, which is why each of them
  // describes a file that fails the NEXT phase - --dump-ast still dumps a tree
  // that does not check. This one has to RUN lowering, whose precondition is a
  // program check() accepted, so on a file with a type error it prints nothing
  // and exits 1. There is no layer below the failure to inspect here, because
  // the failure is what makes the layer unreachable.
  //
  // Lowering happens inside the branch rather than unconditionally because
  // nothing else consumes it yet; when something does, this moves out and the
  // dump becomes uniform again. The result is a local, so it is destroyed
  // before `prog` - it holds declaration pointers into the tree, per the
  // ordering argument above.
  if (md == DumpMode::Ir || md == DumpMode::Normal) {

    ir::LoweredProgram lowered = ir::lower_program(*prog, *symbols);

    // The two flags share a phase and a format, and differ by one rewrite. A
    // normalized Morph is still a Morph, so print_ir describes both and the
    // flag is the only thing that says which one is on screen.
    //
    // In place is safe: normalize takes a const reference and the whole new
    // tree exists before the move-assignment that replaces the old one.
    if (md == DumpMode::Normal) {
      for (auto& [decl, morph] : lowered) {
        morph = ir::normalize(morph);
      }
    }

    ir::print_ir(lowered, std::cout);
  }

  return 0;

}
