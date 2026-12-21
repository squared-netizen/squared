# AGENTS.md — {{project_name}}

Conventions for this workspace. Seeded by squared-pg; yours to change.

## Ground rules

- **Write code in `sq_app/`.** That is the user working directory. You should
  never need to edit anything outside it to develop the application.
- **Never edit `sq/build/` or anything under `sq_kit/`.** Those are
  generator-owned and are rewritten on update; changes there are lost.
  Project-wide build settings go in `build.lua`, which is yours
  (`sq/build/template.lua` lists every setting).
- **The build globs.** Every `.cpp` and `.cppm` under `sq_app/src/`, and every
  `.cppm` under `sq_app/modules/`, is compiled. There is no source list to keep
  in sync.

## Language

C++23, as squared is: `import std;` works. The build sets
`-std=c++23 -stdlib=libc++ -Wall -Wextra -Wpedantic`; keep it warning-free.

Prefer the standard library, and modules: `import std;`, `import cli;`, no
headers of your own. Parse text with patterns (kit.cli's words, squared's
`sq.text`), never `<regex>`. Errors are returned (`sq.errors` codes), never
thrown.

Layout: squared's, in `.clang-format`: Allman braces, the return type on
the line above the name, 60 columns, 4-space indent.

## Kits

`import cli;` (kit.cli, namespace `sq::cli`): words, a command table, options,
colour and clear codes, and the console. The program's commands are a table
in `sq_app/modules/app.cppm`.

If `kit.lua` was applied, `import lua;` gives Lua 5.4's C API (built with
the app) and `sq_app/lua/` holds the scripts.

## Before committing

```sh
sqmake          # warning-free
sqmake test     # if you have added tests under test/
square verify   # nothing generated changed by hand
```
