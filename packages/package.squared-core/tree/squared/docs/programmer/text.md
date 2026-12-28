# text

`import sq.text;` &mdash; text as squared reads it: UTF-8 one code point at a
time, where a byte is as a line and column, and patterns to find and rewrite
with. It depends on sq.errors alone, so a tool that only reads text takes it
without JSON or zstd.

## UTF-8 and places

- `decode_utf8(text, at)` gives the code point at byte `at` and its length.
  A byte that does not begin valid UTF-8 is one character,
  `invalid_code_point`.
- `text_place(text, at)` gives the line and column (both from 1) of byte
  `at`, for showing an error. A column counts characters, not bytes.

## Words typed in a search

`words_match(query, fields)` says whether every word of `query` starts a word
in one of `fields`, case ignored for ASCII letters: "tab wid" matches "Tab
width". A word is a run of letters and digits, and a capital after a small
letter starts one ("build" finds "SqBuild"). It allocates nothing, so a
search line can call it every keystroke.

## A search bar's line: `Query`

Every squared search bar reads its line with `Query::parse(line)`, so the
same line finds the same things in every app (docs/plans/search-and-files.md):

| Line | Read as |
|---|---|
| `tab wid` | words: each starts a word (`words_match`) |
| `match '"tab" %s+ %d'` | sqedit's command: the PEG found anywhere in a text |
| `match -v -x -F PATTERN` | `-v` the texts it is not in, `-x` the whole text, `-F` literal |
| `sqedit match '"tab"'` | the same, as typed in a terminal |

The line is split as a shell splits it (`'...'`, `"..."`, `\`), so a line
copied from zsh works unchanged; sqedit's output options (`-o -c -q -n`) are
taken and do nothing. `match` begins a pattern only when what follows is
one: `match brackets` is two words (no rule is named `brackets`), and
`problem()` says so. After `sqedit`, an error is an error: `kind()` is
`broken`, nothing matches, and `problem()` is sqedit's message
(`pattern:1:5: expected a closing quote`).

```cpp
const sq::text::Query query = sq::text::Query::parse( bar_text );
const std::array<std::string_view, 2> texts{ entry.label, entry.describe };
if( query.matches( texts ) ) { /* keep it */ }
```

A pattern gets `Query::steps_per_text` steps a text, so a pattern that
backtracks too much finds nothing rather than freezing the screen.

## Patterns

A pattern is a parsing expression grammar written as LPeg's `re` module
writes it: `"text"`, `.`, `[a-z]`, `%d`, `p q`, `p / q`, `p*`, `p+`, `p?`,
`&p`, `!p`, `{p}`, `{:name: p :}`, `{~ p ~}`, `p -> 'text'`, and rules
(`name <- p`). `text/pattern.cppm` lists every form.

```cpp
auto p = sq::text::Pattern::compile(R"({:key: %w+ :} %s* "=")");
if (!p.has_value()) {
    const auto place = sq::text::pattern_place(p.error(), source);
    log(place.line, place.column, p.error().what());
    return;
}
if (auto m = p->find(line); m.has_value() && *m) {
    use((*m)->named("key")->value);
}
```

- `compile(source, grammars, options)` takes named rules from .peg files
  (`load_pattern_grammar`) that the pattern may call; `literal(text)` matches
  text exactly.
- `match(subject, at)` matches at `at`; `find(subject, from)` looks for the
  first match at or after `from`. Each gives an empty optional for no match,
  and an error (`TooManySteps`, `TooDeep`) when a pattern would run without
  end. `PatternLimits` sets both limits.
- A compile error's `at` counts through the pattern, then each grammar, with
  one byte between them; `pattern_place` says which text, line and column.

## Replacements

`Replacement::compile(text)` reads what a match is replaced with, once;
`expand(subject, match, out)` appends it for one match. In it, `{0}` is the
whole match, `{1}`, `{2}` the captures in order, `{name}` a named capture,
`{{` and `}}` a brace, and `\n`, `\t`, `\\` a newline, a tab and a backslash.
sqedit's `sub`, Code's Replace and refactor recipes all write it this way.
A brace left open or one that closes nothing fails at compile; a capture the
match does not have fails at expand. Either error's `at` is its byte in the
replacement.

## Changes planned, then made

A refactor plans its changes, shows them, and makes them all or none, never
over a text that moved on since:

```cpp
const sq::text::TextStamp stamp = sq::text::stamp_of(text);
auto changes = sq::text::plan_changes(text, *pattern, *replacement);  // by line; {.whole = true} across lines
// ... show them ...
auto made = sq::text::apply_changes(text_now, stamp, *changes);
if (!made.has_value()) { /* Changed, Overlapping or OutOfRange: nothing made */ }
```

- `TextChange` is bytes `[begin, end)` replaced by `text`; changes are in
  order and do not overlap.
- `stamp_of` is the text's size and a 64-bit hash: `apply_changes` refuses
  a text whose stamp differs (`ChangeErrorCode::Changed`).
- `plan_changes` skips empty matches; a pattern's limit or a capture the
  replacement asks for and the match lacks is its error.
- `compose_changes(text, earlier, later)` makes two plans one: `later` was
  planned over `text` with `earlier` made (a refactor's second replace over
  the same file), and the result is one plan over `text` itself that makes
  the same. A later change that overlaps or meets an earlier one becomes one
  change with it, so each change still has its place in `text` to show.

Matching allocates nothing past its two stacks, which grow only when a match
needs them. Compiling and matching use no exceptions.
