# text

`sq.text`: `text/utf8.cppm` (decode_utf8, text_place) and
`text/pattern.cppm` (Pattern), with the compiled form in
`text/src/pattern_program.cppm` and the parser, compiler and machine in
`text/src/pattern.cpp`.

## Why a module of its own

Patterns were sqedit's engine (src/peg.cppm there). They moved into squared
so that sqedit, Code's Find and refactor recipes read a pattern the same way.
sq.data now holds JSON, msgpack and zstd; a tool that only reads text
(sqedit, which squared's own checks run) would carry yyjson and zstd for
nothing. sq.text depends on sq.errors alone.

## Errors without exceptions

The parser keeps the first error on its `Tree` and jumps to the end of its
text. Every rule stops at the end, so the recursive parse unwinds by its own
paths, and each place that would read past a failure returns at once (a
name, a class name, a quoted text, a primary). The compiler records the
first error the same way and stops after resolving calls and after checking
repetitions. `Pattern::compile` and `load_pattern_grammar` read the error off
the tree.

## The machine

A backtracking machine (Medeiros and Ierusalimschy, "A Parsing Machine for
PEGs", 2008). Each instruction is 8 bytes. The set of bytes a match can
start with (worked out through optional heads, choices, sets and rule calls)
lets `find` skip every other byte without running the machine; one byte is
found with memchr. `find` keeps the machine's two stacks between the places
it tries, so a search allocates once, not once per place (a refactor over all
of squared went from 38 million allocations to under 1 million, and from 1.2 s
to 0.2 s). The step limit (50 million) and depth limit (100,000) turn a
runaway pattern into an error.

It keeps no memo table. Ford's packrat parser ("Packrat Parsing", 2002)
remembers every rule's result at every position, which makes matching linear
but costs memory in proportion to the text times the rules. This machine
reparses when it backtracks instead, as LPeg does: LPeg's authors found it
faster on real grammars, and it keeps a match's memory to its two stacks,
which suits RAM first. The cost is the worst case: a grammar that backtracks
over the same text again and again can take exponential time, and the step
limit is what stops it. So speed work here makes each try cheaper (below),
not each result remembered.

Two instructions come from LPeg. A repeated set (`[^*]*`, `%s+`) is one
`Span` that reads the whole run, not a choice and a commit per character. A
choice's alternative that must take a byte, and whose first bytes the
compiler can work out, gets a `Test` before it: at any other byte the
machine jumps to the next alternative without pushing a choice. Most places
a search tries fail at the first byte, so this is where its time goes: with
both, sqedit's scan of squared's comments and strings (cpp.peg) went from
0.29 s to 0.14 s.

## Back references

`=name` matches the text that the last closed `{:name: :}` capture matched, as
LPeg's re writes it. It is the one piece a C++ raw string needs: its close is
`)` then its own delimiter, whatever that is (`R"lua(...)lua"`), which no PEG
without it can say. The machine finds the capture among its marks, so a
choice that backtracks past it forgets it too; a capture still open around
the reference is not one yet, and the reference fails. A name no capture in
the pattern or its grammars has is a compile error (NoSuchBackReference).

This goes beyond PEG as Ford defined it ("Parsing Expression Grammars", 2004),
which has no back references; it is LPeg's extension. It costs one compare of
the captured text where `=name` is used, and nothing in a pattern without it.

## Tests

`text/test/pattern_test.cpp`: sqedit's tests, moved with the engine, plus
every error code and place, `decode_utf8` and `text_place`.
