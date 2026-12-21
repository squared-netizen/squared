# Your workspace

`sq_app/` is the **user working directory**. Everything in it is yours.

The generator guarantees two things about this directory (Generator
Architecture §2.7.3):

- you never need to edit anything outside it to develop the application;
- it never writes a `generated`-class file inside it, so nothing here is at
  risk of being overwritten on a later update.

## Layout

```text
sq_app/src/      your sources (*.cpp): main.cpp starts the program
sq_app/modules/  your modules (*.cppm), ordered by what they import
sq_app/assets/   files the app reads at run time (its settings.json, images)
test/            tests, each a .cpp with its own main: `sqmake test`
docs/            your notes: design, decisions, how-tos (this file is one)
```

Add files freely. The build globs; there is no list to maintain.

## What you can use

`import cli;` from kit.cli (namespace `sq::cli`): a typed line split into
words (`split_words`, with "quotes" and \ escapes), a table of commands
(`run_command`, `print_help`), a program's own options (`read_options`:
`--name=value`, `-v`, `--`), ANSI colour and clear codes (`foreground`,
`ansi::clear`, and `colour_enabled()`, false in a pipe or under `NO_COLOR`),
and the console (`read_line`, `ask`, `confirm`, `parse_number`). Built on
squared's `sq.text`, so squared must be installed (`pkg install squared`).

`import lua;` — from kit.lua, if it was applied: Lua 5.4's whole C API
(`luaL_newstate`, `luaL_dostring`, `lua_tostring`, ...), as a Lua tutorial
writes it. Lua is built with the app; nothing to install.
