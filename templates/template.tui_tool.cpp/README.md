# template.tui_tool.cpp

A C++23 terminal tool, made to grow: its core (`sq_app/modules/core/`) knows
nothing of the terminal, so a test drives it with no screen, and its
frontend (`sq_app/modules/prompt.cppm`, `main.cpp`) draws it with squared-tui
(`sq.tui`). Text is parsed with sqedit's PEG (`third_party/sqedit`,
`import sqedit.peg;`), never with `<regex>`: every build refuses it.

The house style comes with it: Allman braces and a return type on a line
of its own (`.clang-format`), the C++ Core Guidelines with bugprone,
performance, modernize and readability (`.clang-tidy`, which clangd runs as
you type), the standard library before anything else, C++23 with
`import std;`. `docs/` is for design documents.

The example parses vi-style commands (`3dw`, `dd`, `j`) with a grammar and
says what each one is.

It is written against `package.squared-tui` (its `requires.packages`), which
sqpg adds with it, and says so (D-082).

```sh
sqpg new NAME --template template.tui_tool.cpp
```

Everything under `tree/` is copied into the workspace; `{{name}}` is
substituted. This file is beside `tree/`, not in it.
