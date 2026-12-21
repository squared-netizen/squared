# AGENTS.md — {{project_name}}

Conventions for this workspace. Seeded by squared-pg; yours to change.

## Ground rules

- **Write code in `sq_app/`.** That is the user working directory.
- **Never edit `sq/build/`.** It is generator-owned and rewritten on update.
  Project-wide build settings go in `build.lua` (`sq/build/template.lua`
  lists every setting).
- **`sq_pkg/squared_tui/` is package.squared-tui's, shared**: change it if you
  must, and an update says where it and the package differ.
- **`third_party/sqedit/` is a copy of sqedit's `peg.cppm`**: take a newer
  one by copying it again, never by editing it.
- **The build globs.** Every `.cppm` and `.cpp` under `sq_app/src/`, and
  every `.cppm` under `sq_app/modules/`, is compiled; there is no list to keep.

## Language and style

- C++23 with modules and `import std;`; the standard library first.
- The C++ Core Guidelines wherever they apply (`.clang-tidy` turns them on).
- squared's layout (`.clang-format`): Allman braces, the return type on the
  line above the name, 60 columns, 4-space indent; `sqmake format` lays a
  file out, `sqmake lint` checks.
- Parse text with sqedit's PEG (`import sqedit.peg;`), never `<regex>`.
- The build sets `-Wall -Wextra -Wpedantic -Wconversion -Wshadow`; keep it
  warning-free.

## The shape of the program

- `sq_app/modules/core/` is the core: no `sq.tui`, no drawing, no terminal.
  Keys or text go in, structured results come out, and a test drives it
  alone.
- `prompt.cppm` is the frontend: it asks the core and draws the answer, a
  module so a test draws it into `sq::tui::Test` with no terminal.
- `main.cpp` runs the loop and nothing else.
- Draw the whole screen from the state each time; `Terminal::show` sends only
  what changed.
- Design documents go in `docs/`.

## Before committing

```sh
sqmake          # warning-free
sqmake test     # the tests pass
sqmake lint     # laid out as .clang-format says
square verify   # nothing generated changed by hand
```
