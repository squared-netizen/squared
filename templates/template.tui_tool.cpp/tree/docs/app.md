# Your workspace

`sq_app/` is the **user working directory**. Everything in it is yours; the
generator never writes here after making it.

```text
sq_app/src/           the loop (main.cpp): all compiled
sq_app/modules/core/  the core: no terminal (command.cppm)
sq_app/modules/       the frontend (prompt.cppm)
sq_app/assets/        files the app reads at run time (its settings.json, images)
test/                 tests, each a .cpp with its own main: `sqmake test`
docs/                 your notes: design, decisions, how-tos (this file is one)
```

## What you can use

`import sq.text;`: squared's parsing expression grammars (the syntax is in
squared's docs, `developer/text.md`). `sq::text::Pattern::compile(grammar)`,
then `match` or `find`; `PatternMatch::named("name")` for a capture. A
failure is an error code (`PatternError`, `what()` for its words), never a
string.


`import sq.tui;`, squared-tui (package.squared-tui, in `sq_pkg/squared_tui/`):

| Type | For |
|---|---|
| `Terminal` | the terminal in raw mode: `open()`, `next(timeout)` (keys, mouse, paste, resize), `show(screen)` |
| `Screen`, `View` | a grid of cells: `put`, `fill`, `box`, `clear`; a View is a rectangle of it with its own (0, 0) |
| `Style`, `rgb` | colours (24-bit) and attributes (bold, underline, ...) |
| `Key`, `KeyName` | a key: `key == U'q'` for a plain character, `key.name == KeyName::up` for a named one |
| `Test` | a Screen rendered into squared's terminal emulator, read back as text |
| `Simple` | the first step for a learner: `clear`, `put`, `show`, `key()` |
