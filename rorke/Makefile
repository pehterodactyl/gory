# ============================================================================
#  Rorke - the compiler for the gory categorical language
# ============================================================================
#  Layout-agnostic by design: sources are discovered by recursively globbing
#  src/, so src/ may stay flat (token.cpp, lexer.cpp, ...) or be split one
#  directory per compiler phase (src/lexer/, src/parser/, src/sema/, src/ir/)
#  without any change here. Reorganising the tree does not touch the build.
#
#  Object files and dependency files live out of tree under build/<mode>/,
#  mirroring the src/ layout, so a clean is a single rm and the source tree
#  never accumulates artifacts.
#
#  Targets:
#     make              build (debug mode)
#     make BUILD=release
#     make run ARGS=...
#     make test            run the golden-file suites and the unit binaries
#     make unit            run only the unit binaries
#     make bless           record current output as expected
#     make clean
# ============================================================================

CXX      ?= g++
CXXSTD   := -std=c++20

# -Wshadow matters more than usual here: a recursive-descent parser is full of
# small scopes holding similarly named tokens, and a shadowed variable there is
# an easy and very confusing bug. Add -Wconversion if you want it; it is useful
# but noisy around size_t/int mixing, so it is left off by default.
WARN     := -Wall -Wextra -Wpedantic -Wshadow

# Debug is the default because almost all work on a compiler is debugging it.
# The sanitizers are worth their slowdown here: an AST is a graph of owning
# pointers, and use-after-free in a tree walk is otherwise painful to localise.
BUILD    ?= debug
ifeq ($(BUILD),release)
  OPT      := -O2 -DNDEBUG
  SANITIZE :=
else
  OPT      := -O0 -g3
  SANITIZE := -fsanitize=address,undefined
endif

SRC_DIR   := src
BUILD_DIR := build/$(BUILD)
BIN       := $(BUILD_DIR)/rorke

# Recursive wildcard. GNU make has no built-in for this, so it is the standard
# two-line recursion: for every entry in a directory, recurse into it and also
# keep the entries matching the pattern.
rwildcard = $(foreach d,$(wildcard $(1:=/*)),$(call rwildcard,$d,$2) \
              $(filter $(subst *,%,$2),$d))

SRCS := $(strip $(call rwildcard,$(SRC_DIR),*.cpp))
OBJS := $(SRCS:$(SRC_DIR)/%.cpp=$(BUILD_DIR)/%.o)
DEPS := $(OBJS:.o=.d)

# -I src so headers are included by path from the source root (for example
# "lexer/token.hpp") regardless of which phase directory includes them. That
# keeps include paths stable when files move between phases.
INCLUDES := -I$(SRC_DIR)

CXXFLAGS := $(CXXSTD) $(WARN) $(OPT) $(SANITIZE) $(INCLUDES)
LDFLAGS  := $(SANITIZE)

.PHONY: all run clean test unit bless tree

# Before any source exists, an unguarded link step would fail with a confusing
# linker error, so say something useful instead.
ifeq ($(SRCS),)
all:
	@echo "No sources found under $(SRC_DIR)/ yet - nothing to build."
	@echo "Add a .cpp there (any depth) and re-run make."
else
all: $(BIN)
endif

$(BIN): $(OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(OBJS) $(LDFLAGS) -o $@
	@echo "built $@"

# -MMD -MP emits a .d file per object listing the headers it used, which the
# include below folds back into the build. Without it, editing a header would
# not trigger a rebuild of the files that include it - the single most common
# way to waste an afternoon chasing a bug you already fixed.
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

-include $(DEPS)

# ============================================================================
#  Unit test binaries
# ============================================================================
#  A unit test is a .cpp under tests/unit/ with its own main(), linked against
#  every project object EXCEPT main.o - which is the only reason this works at
#  all: src/main.cpp holds the driver's main, and two of them will not link.
#  Dropping exactly one object is why the compiler does not have to be split
#  into a library target first.
#
#  One binary per source file, not one binary with a registry: a test that
#  crashes or trips a sanitizer takes down only its own case, and `make unit`
#  still reports the others. The cost is a link per file, which at this size is
#  nothing.
#
#  These are for properties with no .gry behind them. Anything a source file
#  can express belongs in a golden suite instead, where the expectation is
#  readable text rather than C++ - see tests/unit/token_roundtrip.cpp for the
#  shape of the exception.
# ============================================================================

UNIT_DIR  := tests/unit
UNIT_SRCS := $(wildcard $(UNIT_DIR)/*.cpp)
UNIT_BINS := $(UNIT_SRCS:$(UNIT_DIR)/%.cpp=$(BUILD_DIR)/unit/%)

# main.o is excluded by object path rather than by filtering SRCS, so the rule
# keeps working if src/ is reorganised - the same layout-agnosticism the top of
# this file claims.
LIB_OBJS  := $(filter-out $(BUILD_DIR)/main.o,$(OBJS))

$(BUILD_DIR)/unit/%: $(UNIT_DIR)/%.cpp $(LIB_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -MF $@.d $< $(LIB_OBJS) $(LDFLAGS) -o $@

# -MF names the dependency file explicitly here: the output has no suffix for
# -MMD to replace, so without it the .d lands somewhere surprising.
-include $(UNIT_BINS:%=%.d)

run: all
	./$(BIN) $(ARGS)

# ============================================================================
#  Tests
# ============================================================================
#  Golden-file tests. One input per case, plus the exact output it must
#  produce:
#
#     tests/SUITE/NAME.gry     the source
#     tests/SUITE/NAME.out     expected stdout (that suite's dump)
#     tests/SUITE/NAME.err     expected stderr (diagnostics)
#     tests/SUITE/NAME.status  expected exit status; absent means 0
#
#  ONE SUITE PER PHASE that has observable output: tests/lex runs the binary
#  with --dump-tokens, tests/parse with --dump-ast, tests/sema with
#  --dump-symbols, tests/ir with --dump-ir and tests/normal with --dump-normal. A
#  case's directory therefore
#  decides which phase it is testing, and the same NAME may appear in several -
#  results are reported as SUITE/NAME to keep them apart.
#
#  WHY THE TWO STREAMS ARE CAPTURED SEPARATELY rather than merged with 2>&1:
#  cerr is unit-buffered and flushes on every insertion, while cout redirected
#  into a file is fully buffered and flushes at exit. A merged capture would
#  therefore record every diagnostic before every token regardless of the order
#  the program printed them - an artifact of buffering, not behaviour, and one
#  that would silently change the day anyone adds a flush. Separate files also
#  keep a change in the token dump format from breaking the error cases.
#
#  WHY EACH CASE RUNS FROM ITS OWN DIRECTORY with a bare filename: the driver
#  prints back whatever path it was handed, so a run from the project root
#  would bake "tests/parse/" into every expected diagnostic and tie the expected
#  files to the directory make happened to be invoked from. cd-ing in first
#  makes the recorded prefix just "NAME.gry".
#
#  Sanitizer reports also land on stderr, so a use-after-free or a leak in a
#  case shows up as an unexpected .err diff rather than passing unnoticed.
#
#  Failed cases leave their actual output behind as NAME.got-out and
#  NAME.got-err for inspection; passing cases clean up after themselves.
# ============================================================================

# Each suite is DIR:FLAG. The flag is what makes a directory's goldens mean
# anything: tests/lex compares token dumps, tests/parse compares trees,
# tests/sema compares symbol tables, tests/ir compares lowered morphisms,
# tests/normal compares normalized ones, and a case in the wrong directory would
# be checked against the wrong phase's output. Adding a suite is one entry here.
#
# tests/ir and tests/normal are the one pair that DOES share a format, against
# the rule applied to every other suite below. They have to: a normalized Morph
# is still a Morph, so the same printer describes both and a change to the IR
# dump format breaks both suites at once. What separates them is the rewrite,
# which is the thing under test - tests/ir pins down what lowering built, and
# tests/normal pins down what §6 did to it.
#
# The driver prints nothing without a flag, so the flag is not a convenience:
# an unflagged run produces empty stdout and every case would compare equal to
# an empty expectation.
#
# tests/ir and tests/normal are the suites with NO failing cases, and cannot
# have any. Every
# other dump is produced whether or not the next phase succeeds, so a suite can
# hold a program that fails later and still pin down what the phase under test
# made of it. --dump-ir cannot: lowering runs only on a program check()
# accepted, so an ill-typed case there would record an empty stdout, a
# diagnostic on stderr and status 1 - which is a tests/sema case wearing the
# wrong directory's name. What belongs in them is programs that check cleanly
# and whose lowered or normal form is not obvious from the source.
#
# tests/sema is the one suite whose interesting cases are mostly on STDERR.
# Diagnostics are its real product - a program that checks cleanly has nothing
# else to show - so .err and .status carry most of its weight and .out exists
# to pin down what the table ended up holding. It still gets its own flag
# rather than borrowing --dump-ast: sharing one would make a change to the tree
# format break both suites at once, which is the same reason tests/lex does not
# reuse the parser's output.
LEX_DIR     := tests/lex
PARSE_DIR   := tests/parse
SEMA_DIR    := tests/sema
IR_DIR      := tests/ir
NORMAL_DIR  := tests/normal
TEST_SUITES := $(LEX_DIR):--dump-tokens $(PARSE_DIR):--dump-ast \
               $(SEMA_DIR):--dump-symbols $(IR_DIR):--dump-ir \
               $(NORMAL_DIR):--dump-normal
TEST_DIRS   := $(LEX_DIR) $(PARSE_DIR) $(SEMA_DIR) $(IR_DIR) $(NORMAL_DIR)

# An empty suite is a NOTE, not an early exit: with more than one directory,
# tests/parse having no cases must not stop tests/lex from running.
test: all $(UNIT_BINS)
	@bin='$(abspath $(BIN))'; pass=0; fail=0; \
	for b in $(UNIT_BINS); do \
	  n=`basename "$$b"`; \
	  if ./"$$b"; then \
	    echo "PASS  unit/$$n"; pass=$$((pass+1)); \
	  else \
	    echo "FAIL  unit/$$n"; fail=$$((fail+1)); \
	  fi; \
	done; \
	for suite in $(TEST_SUITES); do \
	  d=`echo "$$suite" | cut -d: -f1`; flag=`echo "$$suite" | cut -d: -f2`; \
	  s=`basename "$$d"`; \
	  cases=`ls "$$d"/*.gry 2>/dev/null`; \
	  if [ -z "$$cases" ]; then \
	    echo "note: no cases in $$d/ - add NAME.gry there, then run 'make bless'"; \
	    continue; \
	  fi; \
	  for c in $$cases; do \
	    n=`basename "$$c" .gry`; \
	    if [ ! -f "$$d/$$n.out" ] || [ ! -f "$$d/$$n.err" ]; then \
	      echo "MISS  $$s/$$n  (no expected files - run 'make bless')"; \
	      fail=$$((fail+1)); continue; \
	    fi; \
	    ( cd "$$d" && "$$bin" "$$flag" "$$n.gry" >"$$n.got-out" 2>"$$n.got-err" ); \
	    got=$$?; want=0; \
	    if [ -f "$$d/$$n.status" ]; then want=`cat "$$d/$$n.status"`; fi; \
	    bad=''; \
	    cmp -s "$$d/$$n.out" "$$d/$$n.got-out" || bad="$$bad stdout"; \
	    cmp -s "$$d/$$n.err" "$$d/$$n.got-err" || bad="$$bad stderr"; \
	    if [ "$$got" != "$$want" ]; then bad="$$bad status($$got,want $$want)"; fi; \
	    if [ -z "$$bad" ]; then \
	      echo "PASS  $$s/$$n"; \
	      rm -f "$$d/$$n.got-out" "$$d/$$n.got-err"; \
	      pass=$$((pass+1)); \
	    else \
	      echo "FAIL  $$s/$$n -$$bad"; \
	      case "$$bad" in *stdout*) diff -u "$$d/$$n.out" "$$d/$$n.got-out" | sed 's/^/        /';; esac; \
	      case "$$bad" in *stderr*) diff -u "$$d/$$n.err" "$$d/$$n.got-err" | sed 's/^/        /';; esac; \
	      fail=$$((fail+1)); \
	    fi; \
	  done; \
	done; \
	echo "$$pass passed, $$fail failed"; \
	[ "$$fail" = 0 ]

# The unit binaries on their own, for when the golden suites are not what is
# being worked on. Deliberately NOT a second tally: it stops at the first
# failure and prints whatever that binary printed, because the count belongs in
# one place and `make test` is where it is. Running this is never a substitute -
# `make test` runs these too, and CI runs `make test`.
unit: $(UNIT_BINS)
	@if [ -z "$(UNIT_BINS)" ]; then \
	  echo "note: no unit tests in $(UNIT_DIR)/ - add NAME.cpp there"; \
	fi; \
	for b in $(UNIT_BINS); do \
	  echo "running unit/`basename $$b`"; \
	  ./"$$b" || exit 1; \
	done

# Records the CURRENT output of every case as its expected output. This is how
# expected files get created: write NAME.gry by hand, run bless, then READ what
# it wrote before committing it - bless cannot tell correct output from a bug
# it just froze into the suite. Never run it to make a failing test pass
# without reading the diff that test printed first.
#
# .status is written only when the exit status is non-zero, and removed when it
# is zero, so a case that stops failing does not keep a stale expectation.
bless: all
	@bin='$(abspath $(BIN))'; \
	for suite in $(TEST_SUITES); do \
	  d=`echo "$$suite" | cut -d: -f1`; flag=`echo "$$suite" | cut -d: -f2`; \
	  s=`basename "$$d"`; \
	  cases=`ls "$$d"/*.gry 2>/dev/null`; \
	  if [ -z "$$cases" ]; then \
	    echo "note: no cases in $$d/ - nothing to bless"; \
	    continue; \
	  fi; \
	  for c in $$cases; do \
	    n=`basename "$$c" .gry`; \
	    ( cd "$$d" && "$$bin" "$$flag" "$$n.gry" >"$$n.out" 2>"$$n.err" ); \
	    got=$$?; \
	    if [ "$$got" = 0 ]; then rm -f "$$d/$$n.status"; \
	    else echo "$$got" > "$$d/$$n.status"; fi; \
	    rm -f "$$d/$$n.got-out" "$$d/$$n.got-err"; \
	    echo "blessed $$s/$$n (status $$got)"; \
	  done; \
	done; \
	echo "expected files written - read them before committing"


# Sanity check: show make what sources it has discovered.
tree:
	@echo "BUILD   = $(BUILD)"
	@echo "SOURCES ="; for s in $(SRCS); do echo "  $$s"; done
	@echo "BINARY  = $(BIN)"

clean:
	rm -rf build
	for d in $(TEST_DIRS); do rm -f "$$d"/*.got-out "$$d"/*.got-err; done
